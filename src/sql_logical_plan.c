#include<sqltoast/sql_logical_plan.h>

/*
	logical order of the sql clauses

	FROM
	JOIN
	WHERE
	PROJECTION (partial un aggregated)
	GROUP BY / AGGREGATION
	HAVING
	PROJECTION (SELECT)
	DISTINCT
	UNION/INTERSECT/EXCEPT
	ORDER BY
	OFFSET
	LIMIT
*/

#include<sqltoast/sql_expression_iter.h>
#include<sqltoast/sql_expression_clone.h>

#include<cutlery/cutlery_math.h>

#include<stdlib.h>
#include<inttypes.h>

// delete function declarations to keep handy

static void delete_logical_operator(logical_operator* lo_p);

static void delete_logical_plan(logical_plan* lp_p);

// utility toolkit to find aggregate function calls below

typedef struct find_all_aggregates_from_expr_context find_all_aggregates_from_expr_context;
struct find_all_aggregates_from_expr_context
{
	cy_uint aggregate_depth;
	cy_uint max_aggregate_depth;
	arraylist* aggregates_found;
	const schema_query_interface* sqi;
	int* error;
};

static traversal_status find_all_aggregates_from_expr_pre_order_callback(const sql_expression* expr, void* context)
{
	find_all_aggregates_from_expr_context* faafec = context;

	if(expr->type == SQL_FUNCTION_CALL)
	{
		int func_type = faafec->sqi->fetch_function_types_by_name(&(expr->func_name), expr->aggregate_mode, faafec->sqi->schema_context);

		if(func_type == 0)
		{
			(*(faafec->error)) = LOGICAL_PLAN_UNIDENTIFIED_FUNCTION;
			return EXIT_ITERATION;
		}
		else if(func_type == AGGREGATE_FUNCTION)
		{
			faafec->aggregate_depth++;
			faafec->max_aggregate_depth = max(faafec->max_aggregate_depth, faafec->aggregate_depth);

			if(is_full_arraylist(faafec->aggregates_found) && !expand_arraylist(faafec->aggregates_found))
				exit(-1);
			push_back_to_arraylist(faafec->aggregates_found, expr);
		}
	}

	return CONTINUE_ITERATION;
}

static void find_all_aggregates_from_expr_post_order_callback(const sql_expression* expr, void* context)
{
	find_all_aggregates_from_expr_context* faafec = context;

	if(expr->type == SQL_FUNCTION_CALL)
	{
		int func_type = faafec->sqi->fetch_function_types_by_name(&(expr->func_name), expr->aggregate_mode, faafec->sqi->schema_context);
		if(func_type == AGGREGATE_FUNCTION)
			faafec->aggregate_depth--;
	}
}

static int find_all_aggregates_from_expr(const sql_expression* expr, const schema_query_interface* sqi, arraylist* aggregates_found)
{
	int error = 0;
	initialize_arraylist(aggregates_found, 0);
	find_all_aggregates_from_expr_context faafec = {
		.aggregate_depth = 0,
		.max_aggregate_depth = 0,
		.aggregates_found = aggregates_found,
		.sqi = sqi,
		.error = &error,
	};

	iterate_over_sql_expr(expr, find_all_aggregates_from_expr_pre_order_callback, find_all_aggregates_from_expr_post_order_callback, &faafec);
	if(error)
	{
		deinitialize_arraylist(aggregates_found);
		return error;
	}
	if(faafec.max_aggregate_depth > 1)
	{
		deinitialize_arraylist(aggregates_found);
		return LOGICAL_PLAN_AGGREATION_DEPTH_TOO_HIGH;
	}
	return LOGICAL_PLAN_SUCCESS;
}

// utility toolkit to find variable references below

typedef struct find_all_variables_from_expr_context find_all_variables_from_expr_context;
struct find_all_variables_from_expr_context
{
	arraylist* variables_found;
};

static traversal_status find_all_variables_from_expr_pre_order_callback(const sql_expression* expr, void* context)
{
	find_all_variables_from_expr_context* favfec = context;

	if(expr->type == SQL_VAR)
	{
		if(is_full_arraylist(favfec->variables_found) && !expand_arraylist(favfec->variables_found))
			exit(-1);
		push_back_to_arraylist(favfec->variables_found, expr);
	}

	return CONTINUE_ITERATION;
}

static int find_all_variables_from_expr(const sql_expression* expr, arraylist* variables_found)
{
	initialize_arraylist(variables_found, 0);
	find_all_variables_from_expr_context favfec = {
		.variables_found = variables_found,
	};

	iterate_over_sql_expr(expr, find_all_variables_from_expr_pre_order_callback, NULL, &favfec);

	return LOGICAL_PLAN_SUCCESS;
}

// utility toolkit to find sub_query references below

typedef struct find_all_sub_query_from_expr_context find_all_sub_query_from_expr_context;
struct find_all_sub_query_from_expr_context
{
	arraylist* sub_queries_found;
};

static traversal_status find_all_sub_queries_from_expr_pre_order_callback(const sql_expression* expr, void* context)
{
	find_all_sub_query_from_expr_context* fasfec = context;

	if(expr->type == SQL_EXISTS || expr->type == SQL_SUB_QUERY)
	{
		if(is_full_arraylist(fasfec->sub_queries_found) && !expand_arraylist(fasfec->sub_queries_found))
			exit(-1);
		push_back_to_arraylist(fasfec->sub_queries_found, expr->sub_query);
	}
	else if(expr->type == SQL_IN && expr->in_sub_query != NULL)
	{
		if(is_full_arraylist(fasfec->sub_queries_found) && !expand_arraylist(fasfec->sub_queries_found))
			exit(-1);
		push_back_to_arraylist(fasfec->sub_queries_found, expr->in_sub_query);
	}
	else if((expr->type == SQL_GT || expr->type == SQL_GTE || expr->type == SQL_LT || expr->type == SQL_LTE || expr->type == SQL_EQ || expr->type == SQL_NEQ) && (expr->cmp_rhs_quantfier != SQL_CMP_NONE))
	{
		if(is_full_arraylist(fasfec->sub_queries_found) && !expand_arraylist(fasfec->sub_queries_found))
			exit(-1);
		push_back_to_arraylist(fasfec->sub_queries_found, expr->right_sub_query);
	}

	return CONTINUE_ITERATION;
}

static int collect_all_sub_queries_from_expr(const sql_expression* expr, arraylist* sub_queries_found)
{
	find_all_sub_query_from_expr_context fasfec = {
		.sub_queries_found = sub_queries_found,
	};

	iterate_over_sql_expr(expr, find_all_sub_queries_from_expr_pre_order_callback, NULL, &fasfec);

	return LOGICAL_PLAN_SUCCESS;
}

// create an intermediate variable query variable name for the intermediate tuple from query plan

static void get_unique_interim_variable_or_tuple_name_for_logical_query_plan(dstring* interim_variable_name, const char* prefix, logical_query_plan* lqp_p)
{
	init_empty_dstring(interim_variable_name, 0);
	if(!snprintf_dstring(interim_variable_name, "%s_%"PRIu64, prefix, lqp_p->interim_var_counter++))
		exit(-1);
}

// get referenced variable

// varible_unambiguous_name will be set to the unambiguous name for this variable whose tuple name is not yet known
static int reference_variable_from_operator(const logical_operator* lo_p, const dstring* varible_name, dstring* varible_unambiguous_name)
{
	if(lo_p == NULL)
		return 0;

	logical_attr_def* lad_p = get_attr_def_by_identifier_from_logical_tuple_def(lo_p->input_operator->output_def, varible_name);
	if(lad_p != NULL)
	{
		init_empty_dstring(varible_unambiguous_name, 0);
		if(!snprintf_dstring(varible_unambiguous_name, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(lo_p->input_operator->output_def->name)), printf_dstring_params(&(lad_p->name))))
			exit(-1);
		return 1;
	}

	if((
		lo_p->type == INNER_JOIN_LOGI_OP ||
		lo_p->type == LEFT_JOIN_LOGI_OP  ||
		lo_p->type == RIGHT_JOIN_LOGI_OP ||
		lo_p->type == FULL_JOIN_LOGI_OP  ||
		lo_p->type == SEMI_JOIN_LOGI_OP  ||
		lo_p->type == ANTI_JOIN_LOGI_OP
	) && lo_p->right_input_operator != NULL)
	{
		lad_p = get_attr_def_by_identifier_from_logical_tuple_def(lo_p->right_input_operator->output_def, varible_name);
		if(lad_p != NULL)
		{
			init_empty_dstring(varible_unambiguous_name, 0);
			if(!snprintf_dstring(varible_unambiguous_name, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(lo_p->right_input_operator->output_def->name)), printf_dstring_params(&(lad_p->name))))
				exit(-1);
			return 1;
		}
	}

	if(lo_p->parent_plan->parent_operator == NULL)
		return 0;

	// try getting it resolved by the parent operator
	return reference_variable_from_operator(lo_p->parent_plan->parent_operator, varible_name, varible_unambiguous_name);
}

static int disambiguate_variable_from_operator_output(const logical_operator* lo_p, const dstring* varible_name, dstring* varible_unambiguous_name)
{
	if(lo_p == NULL)
		return 0;

	int result = 0;

	switch(lo_p->type)
	{
		// real sources, we do not go above them
		case TABLE_SCAN_LOGI_OP :
		case CTE_SCAN_LOGI_OP :
		case RENAME_LOGI_OP :
		case INNER_JOIN_LOGI_OP :
		case LEFT_JOIN_LOGI_OP :
		case RIGHT_JOIN_LOGI_OP :
		case FULL_JOIN_LOGI_OP :
		{
			logical_attr_def* lad_p = get_attr_def_by_identifier_from_logical_tuple_def(lo_p->input_operator->output_def, varible_name);
			if(lad_p != NULL)
			{
				init_empty_dstring(varible_unambiguous_name, 0);
				if(!snprintf_dstring(varible_unambiguous_name, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(lo_p->input_operator->output_def->name)), printf_dstring_params(&(lad_p->name))))
					exit(-1);
				result = 1;
			}
			else if(lo_p->parent_plan->parent_operator != NULL) // this sub query lives in some parent operator, so check this operators inputs too
			{
				// this sub-query has access to every thing that it's parent operator can access from its input, but not the output of this parent operator

				result = disambiguate_variable_from_operator_output(lo_p->parent_plan->parent_operator->input_operator, varible_name, varible_unambiguous_name);

				if((result == 0) &&
				(lo_p->type == INNER_JOIN_LOGI_OP || lo_p->type == LEFT_JOIN_LOGI_OP || lo_p->type == RIGHT_JOIN_LOGI_OP || lo_p->type == FULL_JOIN_LOGI_OP || lo_p->type == SEMI_JOIN_LOGI_OP || lo_p->type == ANTI_JOIN_LOGI_OP) &&
				(lo_p->parent_plan->parent_operator->right_input_operator != NULL))
					result = disambiguate_variable_from_operator_output(lo_p->parent_plan->parent_operator->right_input_operator, varible_name, varible_unambiguous_name);
			}

			break;
		}

		// never the sources so go above them directly
		case SELECTION_LOGI_OP :
		case PROJECTION_LOGI_OP :
		case AGGREGATION_LOGI_OP :
		case SORT_LOGI_OP :
		case DISTINCT_LOGI_OP :
		case UNION_LOGI_OP :
		case INTERSECT_LOGI_OP :
		case EXCEPT_LOGI_OP :
		case OFFSET_LOGI_OP :
		case LIMIT_LOGI_OP :
		{
			result = disambiguate_variable_from_operator_output(lo_p->input_operator, varible_name, varible_unambiguous_name);
			break;
		}

		// SEMI and ANTI join they should never show up here at thios stage of planning
		default :
		{
			break;
		}
	}

	return result;
}

// gives variables their own unambiguous names, and returns the cloned expr
static sql_expression* disambiguate_variables_for_expression_in_operator(const logical_operator* lo_p, sql_expression* expr, int* error)
{
	arraylist variables;
	find_all_variables_from_expr(expr, &variables);

	dstring* unambiguous_names = malloc(sizeof(dstring) * get_element_count_arraylist(&variables));

	for(cy_uint i = 0; i < get_element_count_arraylist(&variables); i++)
	{
		const sql_expression* var_expr = get_from_front_of_arraylist(&variables, i);

		dstring left_name;
		int left_result = 0;
		if(lo_p->left_input_operator != NULL)
			left_result = disambiguate_variable_from_operator_output(lo_p->left_input_operator, &(var_expr->value), &left_name);

		dstring right_name;
		int right_result = 0;
		if(lo_p->right_input_operator != NULL)
			right_result = disambiguate_variable_from_operator_output(lo_p->right_input_operator, &(var_expr->value), &right_name);

		if(left_result == right_result)
		{
			for(cy_uint j = 0; j < i; j++)
				deinit_dstring(&(unambiguous_names[j]));
			if(left_result && right_result)
			{
				deinit_dstring(&left_name);
				deinit_dstring(&right_name);
				(*error) = LOGICAL_PLAN_AMBIGUOUS_REFERENCE;
				free(unambiguous_names);
				deinitialize_arraylist(&variables);
				return NULL;
			}
			else if(!left_result && !right_result)
			{
				(*error) = LOGICAL_PLAN_UNIDENTIFIED_COLUMN;
				free(unambiguous_names);
				deinitialize_arraylist(&variables);
				return NULL;
			}
		}
		else if(left_result)
			unambiguous_names[i] = left_name;
		else if(right_result)
			unambiguous_names[i] = right_name;
	}

	sql_expression* cloned_expr = clone_sql_expr_from_pre_ordered_naming_list(expr, &variables, unambiguous_names);

	for(cy_uint j = 0; j < get_element_count_arraylist(&variables); j++)
		deinit_dstring(&(unambiguous_names[j]));
	free(unambiguous_names);
	deinitialize_arraylist(&variables);

	return cloned_expr;
}

// default constructor for the logical_operator

static logical_operator* get_new_logical_operator(logical_operator_type type, logical_tuple_def* output_def, logical_plan* parent_plan)
{
	logical_operator* lo_p = malloc(sizeof(logical_operator));

	lo_p->type = type;

	lo_p->input_operator = NULL;
	lo_p->right_input_operator = NULL;

	switch(type)
	{
		case SELECTION_LOGI_OP :
		{
			lo_p->selection_expr = NULL;
			break;
		}
		case PROJECTION_LOGI_OP :
		{
			initialize_sql_expression_hashmap(&(lo_p->projection_exprs), 10);
			break;
		}
		case AGGREGATION_LOGI_OP :
		{
			lo_p->agg_info.keys_count = 0;
			initialize_sql_expression_hashmap(&(lo_p->agg_info.aggregate_function_exprs), 10);
			break;
		}
		case SORT_LOGI_OP :
		{
			lo_p->sort_info.keys_count = 0;
			initialize_arraylist(&(lo_p->sort_info.key_positions), 10);
			break;
		}
		case INNER_JOIN_LOGI_OP :
		case LEFT_JOIN_LOGI_OP :
		case RIGHT_JOIN_LOGI_OP :
		case FULL_JOIN_LOGI_OP :
		case SEMI_JOIN_LOGI_OP :
		case ANTI_JOIN_LOGI_OP :
		{
			lo_p->join_expr = NULL;
			break;
		}
		case UNION_LOGI_OP :
		case INTERSECT_LOGI_OP :
		case EXCEPT_LOGI_OP :
		{
			lo_p->set_op_is_all = 0;
			break;
		}
		case OFFSET_LOGI_OP :
		case LIMIT_LOGI_OP :
		{
			lo_p->count_expr = NULL;
			break;
		}
		default :
			break;
	}

	lo_p->output_def = output_def;

	lo_p->parent_plan = parent_plan;

	// every operator belongs to its plan; keep it there so teardown frees it
	if(is_full_arraylist(&(parent_plan->operators)) && !expand_arraylist(&(parent_plan->operators)))
		exit(-1);
	push_back_to_arraylist(&(parent_plan->operators), lo_p);

	return lo_p;
}

logical_plan* get_new_logical_plan(const dstring* cte_name, logical_operator* parent_operator)
{
	logical_plan* lp_p = malloc(sizeof(logical_plan));
	init_copy_dstring(&(lp_p->cte_name), cte_name);
	lp_p->parent_operator = parent_operator;
	initialize_arraylist(&(lp_p->operators), 0);
	initialize_bstnode(&(lp_p->embed_node_by_cte_name));
	return lp_p;
}

static logical_operator_type logical_op_type_for_join(join_type jt)
{
	switch(jt)
	{
		case INNER_JOIN :  return INNER_JOIN_LOGI_OP;
		case LEFT_JOIN :   return LEFT_JOIN_LOGI_OP;
		case RIGHT_JOIN :  return RIGHT_JOIN_LOGI_OP;
		case FULL_JOIN :   return FULL_JOIN_LOGI_OP;
		case CROSS_JOIN :  return INNER_JOIN_LOGI_OP; // cross join == inner join with a NULL condition
	}
	return INNER_JOIN_LOGI_OP;
}

// get/create logical plan for the given logical query plan recursively

static logical_operator* process_logical_planning_for_dql(const sql_dql* dql, const schema_query_interface* sqi, logical_plan_error* error, logical_plan* lp_p, logical_query_plan* lqp_p);

// must be called only after the parent_operator containing these sub_queries is completely ready
void process_logical_planning_for_sub_queries_of_operator(logical_operator* parent_operator, arraylist* sub_queries, const schema_query_interface* sqi, logical_plan_error* error, logical_query_plan* lqp_p)
{
	for(cy_uint i = 0 ; i < get_element_count_arraylist(sub_queries); i++)
	{
		sql_dql* sub_query = (sql_dql*) get_from_front_of_arraylist(sub_queries, i);
		logical_plan* lp_p = get_new_logical_plan(&get_dstring_pointing_to_literal_cstring(""), NULL);
		lp_p->parent_operator = parent_operator;
		if(is_full_arraylist(&(lqp_p->sub_queries)) && !expand_arraylist(&(lqp_p->sub_queries)))
			exit(-1);
		push_back_to_arraylist(&(lqp_p->sub_queries), lp_p);

		process_logical_planning_for_dql(sub_query, sqi, error, lp_p, lqp_p);
		if(*error)
			return;
	}
}

static logical_operator* process_logical_planning_for_relation_input(const relation_input* ri_p, const schema_query_interface* sqi, logical_plan_error* error, logical_plan* lp_p, logical_query_plan* lqp_p)
{
	logical_operator* lo_out_p = NULL;

	switch(ri_p->type)
	{
		case RELATION :
		{
			logical_tuple_def* table_def = sqi->fetch_table_schema_by_name(&(ri_p->relation_name), sqi->schema_context);
			if(table_def == NULL)
			{
				// check for finding ctes will be done later

				(*error) = LOGICAL_PLAN_UNIDENTIFIED_TABLE;
				return NULL;
			}

			lo_out_p = get_new_logical_operator(TABLE_SCAN_LOGI_OP, table_def, lp_p);
			break;
		}
		case SUB_QUERY :
		{
			lo_out_p = process_logical_planning_for_dql(ri_p->sub_query, sqi, error, lp_p, lqp_p);
			if(*error)
				return NULL;
			break;
		}
		case FUNCTION_CALL :
		{
			(*error) = LOGICAL_PLAN_UNSUPPORTED_QUERY;
			return NULL;
			break;
		}
	}

	if(!is_empty_dstring(&(ri_p->as)))
	{
		logical_operator* scan_op = lo_out_p;
		if(is_empty_arraylist(&(ri_p->columns_as)))
		{
			lo_out_p = get_new_logical_operator(RENAME_LOGI_OP, get_new_logical_tuple_def(&(ri_p->as), get_attrs_count_in_logical_tuple_def(scan_op->output_def)), lp_p);
			lo_out_p->input_operator = scan_op;
			push_back_all_from_logical_tuple_def(lo_out_p->output_def, scan_op->output_def, 0);
		}
		else if(get_element_count_arraylist(&(ri_p->columns_as)) == get_attrs_count_in_logical_tuple_def(scan_op->output_def))
		{
			lo_out_p = get_new_logical_operator(RENAME_LOGI_OP, get_new_logical_tuple_def(&(ri_p->as), get_attrs_count_in_logical_tuple_def(scan_op->output_def)), lp_p);
			lo_out_p->input_operator = scan_op;
			for(cy_uint i = 0; i < get_element_count_arraylist(&(ri_p->columns_as)); i++)
				push_back_new_attr_in_logical_tuple_def(lo_out_p->output_def, get_from_front_of_arraylist(&(ri_p->columns_as), i));
		}
		else
		{
			(*error) = LOGICAL_PLAN_UNIDENTIFIED_COLUMN;
			return NULL;
		}
	}

	return lo_out_p;
}

// lqp_pp is NULL if one does not exist yet, parent_operator is only needed for sub-queries
// returns as output for the last output operator for this partial query plan, and it should exist in the lp_pp if that is returned non-NULL
static logical_operator* process_logical_planning_for_dql(const sql_dql* dql, const schema_query_interface* sqi, logical_plan_error* error, logical_plan* lp_p, logical_query_plan* lqp_p)
{
	(*error) = LOGICAL_PLAN_SUCCESS;

	logical_operator* lo_out_p = NULL;

	switch(dql->type)
	{
		case SET_OPERATION :
		{
			{
				logical_operator* left_input_op = process_logical_planning_for_dql(dql->set_operation.left, sqi, error, lp_p, lqp_p);
				if(*error)
					return NULL;

				logical_operator* right_input_op = process_logical_planning_for_dql(dql->set_operation.right, sqi, error, lp_p, lqp_p);
				if(*error)
					return NULL;

				if(get_attrs_count_in_logical_tuple_def(left_input_op->output_def) != get_attrs_count_in_logical_tuple_def(right_input_op->output_def))
				{
					(*error) = LOGICAL_PLAN_INTERMEDIATE_ATTRIBUTE_COUNT_MISMATCH;
					return NULL;
				}

				dstring interim_set_op_name;
				logical_operator_type set_type;
				switch(dql->set_operation.op_type)
				{
					case SQL_SET_INTERSECT :
					{
						set_type = INTERSECT_LOGI_OP;
						get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&interim_set_op_name, "inter", lqp_p);
						break;
					}
					case SQL_SET_UNION :
					{
						set_type = UNION_LOGI_OP;
						get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&interim_set_op_name, "union", lqp_p);
						break;
					}
					case SQL_SET_EXCEPT :
					{
						set_type = EXCEPT_LOGI_OP;
						get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&interim_set_op_name, "excep", lqp_p);
						break;
					}
				}
				logical_operator* set_op = get_new_logical_operator(set_type, get_new_logical_tuple_def(&interim_set_op_name, 10), lp_p);
				set_op->left_input_operator = left_input_op;
				set_op->right_input_operator = right_input_op;
				set_op->set_op_is_all = (dql->set_operation.op_mod == SQL_RESULT_SET_ALL);
				deinit_dstring(&interim_set_op_name);
				push_back_all_from_logical_tuple_def(set_op->output_def, left_input_op->output_def, 0);

				lo_out_p = set_op;
			}

			// if has order by clause, create it

			// if has offet clause, create it

			// if has limit clause, create it

			break;
		}
		case VALUES_QUERY :
		{
			(*error) = LOGICAL_PLAN_UNSUPPORTED_QUERY;
			return NULL;
		}
		case SELECT_QUERY :
		{
			if(!dql->select_query.has_base_input)
			{
				(*error) = LOGICAL_PLAN_UNSUPPORTED_QUERY;
				lo_out_p = NULL;
				return NULL;
			}

			logical_operator* scanned_input = NULL;
			{
				// decipher from table
				scanned_input = process_logical_planning_for_relation_input(&(dql->select_query.base_input), sqi, error, lp_p, lqp_p);
				lo_out_p = scanned_input;
				if(*error)
					return NULL;

				// decipher joins too one by one
				for(cy_uint i = 0; i < get_element_count_arraylist(&(dql->select_query.joins_with)); i++)
				{
					const join_with* jw = get_from_front_of_arraylist(&(dql->select_query.joins_with), i);

					logical_operator* left_input_op = scanned_input;

					logical_operator* right_input_op = process_logical_planning_for_relation_input(&(jw->input), sqi, error, lp_p, lqp_p);
					if(*error)
						return NULL;

					dstring interim_join_op_name;
					get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&interim_join_op_name, "join", lqp_p);
					logical_operator* join_op = get_new_logical_operator(logical_op_type_for_join(jw->type), get_new_logical_tuple_def(&interim_join_op_name, 10), lp_p);
					deinit_dstring(&interim_join_op_name);
					join_op->left_input_operator = left_input_op;
					join_op->right_input_operator = right_input_op;
					push_back_all_from_logical_tuple_def(join_op->output_def, left_input_op->output_def, (i == 0)); // left needs tagging only on first join
					push_back_all_from_logical_tuple_def(join_op->output_def, right_input_op->output_def, 1);

					switch(jw->condition_type)
					{
						case NO_JOIN_CONDITION :
						{
							join_op->join_expr = NULL;
							break;
						}
						case ON_EXPR_JOIN_CONDITION :
						{
							// get aggregates from join_expr
							arraylist aggregates;
							int agg_err = find_all_aggregates_from_expr(jw->on_expr, sqi, &aggregates);
							if(agg_err)
							{
								(*error) = agg_err;
								return NULL;
							}

							// aggregates must be 0 (a join condition can not contain aggregate functions)
							if(get_element_count_arraylist(&aggregates) > 0)
							{
								deinitialize_arraylist(&aggregates);
								(*error) = LOGICAL_PLAN_AGGREATION_DEPTH_TOO_HIGH;
								return NULL;
							}
							deinitialize_arraylist(&aggregates);

							// clone the join expr, with its variables unambiguously referenced against the join's inputs
							join_op->join_expr = clone_sql_expression_using_unambiguous_variable_names(jw->on_expr, join_op, error);
							if((*error))
								return NULL;

							// find out all sub_queries in join_expr, process them in the list using the above function
							arraylist sub_queries;
							initialize_arraylist(&sub_queries, 0);
							collect_all_sub_queries_from_expr(jw->on_expr, &sub_queries);
							process_logical_planning_for_sub_queries_of_operator(join_op, &sub_queries, sqi, error, lqp_p);
							deinitialize_arraylist(&sub_queries);
							if((*error))
								return NULL;

							break;
						}
						case USING_JOIN_CONDITION :
						{
							(*error) = LOGICAL_PLAN_UNSUPPORTED_QUERY;
							return NULL;
						}
						case NATURAL_JOIN_CONDITION :
						{
							(*error) = LOGICAL_PLAN_UNSUPPORTED_QUERY;
							return NULL;
						}
					}

					scanned_input = join_op;
					lo_out_p = join_op;
				}
			}

			// resolve where expression, ensure no aggregate functions, make operator out of it
			if(dql->select_query.where_expr != NULL)
			{
				dstring interim_where_op_name;
				get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&interim_where_op_name, "wher", lqp_p);
				logical_operator* where_op = get_new_logical_operator(SELECTION_LOGI_OP, get_new_logical_tuple_def(&interim_where_op_name, 10), lp_p);
				deinit_dstring(&interim_where_op_name);
				where_op->input_operator = scanned_input;

				{
					// get aggregates from join_expr
					arraylist aggregates;
					int agg_err = find_all_aggregates_from_expr(dql->select_query.where_expr, sqi, &aggregates);
					if(agg_err)
					{
						(*error) = agg_err;
						return NULL;
					}

					// aggregates must be 0 (a where condition can not contain aggregate functions)
					if(get_element_count_arraylist(&aggregates) > 0)
					{
						deinitialize_arraylist(&aggregates);
						(*error) = LOGICAL_PLAN_AGGREATION_DEPTH_TOO_HIGH;
						return NULL;
					}
					deinitialize_arraylist(&aggregates);

					// clone the where expr, with its variables unambiguously referenced against the where's inputs
					where_op->selection_expr = clone_sql_expression_using_unambiguous_variable_names(dql->select_query.where_expr, where_op, error);
					if((*error))
						return NULL;

					// find out all sub_queries in join_expr, process them in the list using the above function
					arraylist sub_queries;
					initialize_arraylist(&sub_queries, 0);
					collect_all_sub_queries_from_expr(where_op->selection_expr, &sub_queries);
					process_logical_planning_for_sub_queries_of_operator(where_op, &sub_queries, sqi, error, lqp_p);
					deinitialize_arraylist(&sub_queries);
					if((*error))
						return NULL;
				}

				scanned_input = where_op;
				lo_out_p = where_op;
			}

			// if has group by
				// make projection operator for group by keys, ensure it has no aggregate function calls
				// make aggregation operator with only keys
				// make having operator, if it has one, again a selection operator like where clause, for any aggregate function make sure to add it in the aggregation operator
				// make projection operator for final output
			// else
				// analyze all of above if block operators and the ones in order by clause, to see if they have aggregation function call and decide if aggregation having and last projection are needed or not

			// note: if it has group-by or any aggregate call, then latter operators can only access group-by key attributes or aggregate functions on all the columns

			// if has order by clause, create it

			// add rename operator as and when needed

			// if has offet clause, create it

			// if has limit clause, create it

			// process collected sub_queries, and process them right away

			break;
		}
	}

	((sql_dql*) dql)->logical_plan = lp_p; // holder only; not cleared on failure
	return lo_out_p;
}

// callbacks for hash map to find cte-s by name

static int compare_logical_plan_by_cte_name(const void* lp1_vp, const void* lp2_vp)
{
	const logical_plan* lp1_p = lp1_vp;
	const logical_plan* lp2_p = lp2_vp;
	return compare_dstring(&(lp1_p->cte_name), &(lp2_p->cte_name));
}

static cy_uint hash_logical_plan_by_cte_name(const void* lp_vp)
{
	const logical_plan* lp_p = lp_vp;
	cy_uint hash_value = 0;
	const unsigned char* bytes = (unsigned char*) get_byte_array_dstring(&(lp_p->cte_name));
	for(cy_uint i = 0; i < get_char_count_dstring(&(lp_p->cte_name)); i++)
		hash_value = (3 * hash_value + i + 5) + (((cy_uint)(bytes[i])) * 7);
	return hash_value;
}

// create logical query plan, composed of logical plans

logical_query_plan* get_logical_query_plan_for_sql(const sql* sql, const schema_query_interface* sqi, logical_plan_error* error)
{
	(*error) = LOGICAL_PLAN_SUCCESS;

	logical_query_plan* lqp_p = malloc(sizeof(logical_query_plan));

	lqp_p->main_query = NULL;
	initialize_hashmap(&(lqp_p->cte_queries), ELEMENTS_AS_RED_BLACK_BST, 5, &simple_hasher(hash_logical_plan_by_cte_name), &simple_comparator(compare_logical_plan_by_cte_name), offsetof(logical_plan, embed_node_by_cte_name));
	initialize_arraylist(&(lqp_p->sub_queries), 0); // expand if full on use
	lqp_p->interim_var_counter = 1;

	switch(sql->type)
	{
		case DQL :
		{
			// start with all the cte-s

			// then main query, use cte-s by name to reference output_def from it when needed
			lqp_p->main_query = get_new_logical_plan(&get_dstring_pointing_to_literal_cstring(""), NULL);
			process_logical_planning_for_dql(sql->dql_query, sqi, error, lqp_p->main_query, lqp_p);
			if((*error) != LOGICAL_PLAN_SUCCESS)
			{
				delete_logical_query_plan(lqp_p);
				lqp_p = NULL;
			}
			break;
		}
		default :
		{
			(*error) = LOGICAL_PLAN_UNSUPPORTED_QUERY;
			delete_logical_query_plan(lqp_p);
			lqp_p = NULL;
			break;
		}
	}

	return lqp_p;
}

// object deletion machinery below

static void notify_delete_clone_sql_expr(void* resource_p, const void* data_p)
{
	delete_clone_sql_expr((sql_expression*)(data_p));
}

static void notify_delete_sql_expression_hashed_entry(void* resource_p, const void* data_p)
{
	delete_sql_expression_hashed_entry((sql_expression_hashed_entry*)(data_p));
}

// below function is not used so commented
/*
static void notify_delete_logical_operator(void* resource_p, const void* data_p)
{
	delete_logical_operator((logical_operator*)(data_p));
}
*/

static void notify_delete_logical_plan(void* resource_p, const void* data_p)
{
	delete_logical_plan((logical_plan*)(data_p));
}

static void delete_logical_operator(logical_operator* lo_p)
{
	if(lo_p->output_def != NULL)
		delete_logical_tuple_def(lo_p->output_def);

	switch(lo_p->type)
	{
		case SELECTION_LOGI_OP :
		{
			if(lo_p->selection_expr != NULL)
				delete_clone_sql_expr(lo_p->selection_expr);
			break;
		}
		case PROJECTION_LOGI_OP :
		{
			remove_all_from_hashmap(&(lo_p->projection_exprs), &(notifier_interface){NULL, notify_delete_sql_expression_hashed_entry});
			deinitialize_hashmap(&(lo_p->projection_exprs));
			break;
		}
		case AGGREGATION_LOGI_OP :
		{
			remove_all_from_hashmap(&(lo_p->agg_info.aggregate_function_exprs), &(notifier_interface){NULL, notify_delete_sql_expression_hashed_entry});
			deinitialize_hashmap(&(lo_p->agg_info.aggregate_function_exprs));
			break;
		}
		case SORT_LOGI_OP :
		{
			deinitialize_arraylist(&(lo_p->sort_info.key_positions));
			break;
		}
		case INNER_JOIN_LOGI_OP :
		case LEFT_JOIN_LOGI_OP :
		case RIGHT_JOIN_LOGI_OP :
		case FULL_JOIN_LOGI_OP :
		case SEMI_JOIN_LOGI_OP :
		case ANTI_JOIN_LOGI_OP :
		{
			if(lo_p->join_expr != NULL)
				delete_clone_sql_expr(lo_p->join_expr);
			break;
		}
		case OFFSET_LOGI_OP :
		case LIMIT_LOGI_OP :
		{
			if(lo_p->count_expr != NULL)
				delete_clone_sql_expr(lo_p->count_expr);
			break;
		}
		default :
			break;
	}

	free(lo_p);
}

static void delete_logical_plan(logical_plan* lp_p)
{
	deinit_dstring(&(lp_p->cte_name));

	for(cy_uint i = 0; i < get_element_count_arraylist(&(lp_p->operators)); i++)
		delete_logical_operator((logical_operator*) get_from_front_of_arraylist(&(lp_p->operators), i));
	deinitialize_arraylist(&(lp_p->operators));

	free(lp_p);
}

void delete_logical_query_plan(logical_query_plan* lqp_p)
{
	if(lqp_p->main_query != NULL)
		delete_logical_plan(lqp_p->main_query);

	remove_all_from_hashmap(&(lqp_p->cte_queries), &(notifier_interface){NULL, notify_delete_logical_plan});
	deinitialize_hashmap(&(lqp_p->cte_queries));

	for(cy_uint i = 0; i < get_element_count_arraylist(&(lqp_p->sub_queries)); i++)
		delete_logical_plan((logical_plan*) get_from_front_of_arraylist(&(lqp_p->sub_queries), i));
	deinitialize_arraylist(&(lqp_p->sub_queries));

	free(lqp_p);
}