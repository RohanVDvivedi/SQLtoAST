#include<stdio.h>
#include<inttypes.h>

#include<sqltoast/sql_logical_plan.h>
#include<sqltoast/sql_expression_iter.h>
#include<sqltoast/sql_expression_clone.h>

#include<cutlery/cutlery_math.h>

#include<stdlib.h>
#include<inttypes.h>

/*
	logical order of the sql clauses as processed in this file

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

// FORWARD DECLARATIONS FOR LOGICAL PLAN
static logical_plan* get_new_default_logical_plan();

// UTILITIES FOR LOGICAL OPERATOR

char const * const logical_operator_names[] = {
	[TABLE_SCAN_LOGI_OP]         = "TABLE_SCAN",
	[SUB_QUERY_SCAN_LOGI_OP]     = "SUB_QUERY_SCAN",
	[CTE_SCAN_LOGI_OP]           = "CTE_SCAN",
	[SELECTION_LOGI_OP]          = "SELECTION",
	[PROJECTION_LOGI_OP]         = "PROJECTION",
	[RENAME_LOGI_OP]             = "RENAME",
	[AGGREGATION_LOGI_OP]        = "AGGREGATION",
	[SORT_LOGI_OP]               = "SORT",
	[DISTINCT_LOGI_OP]           = "DISTINCT",
	[INNER_JOIN_LOGI_OP]         = "INNER_JOIN",
	[LEFT_JOIN_LOGI_OP]          = "LEFT_JOIN",
	[RIGHT_JOIN_LOGI_OP]         = "RIGHT_JOIN",
	[FULL_JOIN_LOGI_OP]          = "FULL_JOIN",
	[SEMI_JOIN_LOGI_OP]          = "SEMI_JOIN",
	[ANTI_JOIN_LOGI_OP]          = "ANTI_JOIN",
	[LATERAL_MATCHER_LOGI_OP]    = "LATERAL_MATCHER",
	[LATERAL_LEFT_JOIN_LOGI_OP]  = "LATERAL_LEFT_JOIN",
	[LATERAL_INNER_JOIN_LOGI_OP] = "LATERAL_INNER_JOIN",
	[UNION_LOGI_OP]              = "UNION",
	[INTERSECT_LOGI_OP]          = "INTERSECT",
	[EXCEPT_LOGI_OP]             = "EXCEPT",
	[OFFSET_LOGI_OP]             = "OFFSET",
	[LIMIT_LOGI_OP]              = "LIMIT",
};

// access operator->right_input_operator and it's operator->right_input_operator->output_def only if this call succeeds on operator->type
static int is_right_input_def_accessible(logical_operator_type type)
{
	switch(type)
	{
		case INNER_JOIN_LOGI_OP :
		case LEFT_JOIN_LOGI_OP :
		case RIGHT_JOIN_LOGI_OP :
		case FULL_JOIN_LOGI_OP :
		case SEMI_JOIN_LOGI_OP :
		case ANTI_JOIN_LOGI_OP :
			return 1;
		default : // false even for UNION, DISTINCT and EXCEPT as here only the left_input_operator->output_def governs the output_def of these operators
			return 0;
	}
}

// FIND UTILITIES

typedef struct find_all_aggregates_and_variables_from_expr_context find_all_aggregates_and_variables_from_expr_context;
struct find_all_aggregates_and_variables_from_expr_context
{
	arraylist* found;
	const schema_query_interface* sqi;
	logical_plan_error* error;
};
static traversal_status find_all_aggregates_and_variables_from_expr_pre_order_callback(const sql_expression* expr, void* context)
{
	find_all_aggregates_and_variables_from_expr_context* faavfec = context;

	if(expr->type == SQL_FUNCTION_CALL)
	{
		int func_type = faavfec->sqi->fetch_function_types_by_name(&(expr->func_name), expr->aggregate_mode, faavfec->sqi->schema_context);
		if(func_type == 0)
		{
			(*(faavfec->error)) = LOGICAL_PLAN_UNIDENTIFIED_FUNCTION;
			return EXIT_ITERATION;
		}
		else if(func_type == AGGREGATE_FUNCTION)
		{
			if(is_full_arraylist(faavfec->found) && !expand_arraylist(faavfec->found))
				exit(-1);
			push_back_to_arraylist(faavfec->found, expr);
			return SKIP_CHILD_ITERATION;
		}
		else
			return CONTINUE_ITERATION;
	}
	else if(expr->type == SQL_VAR)
	{
		if(is_full_arraylist(faavfec->found) && !expand_arraylist(faavfec->found))
			exit(-1);
		push_back_to_arraylist(faavfec->found, expr);
		return SKIP_CHILD_ITERATION;
	}
	else
		return CONTINUE_ITERATION;
}
static int find_all_aggregates_and_variables_from_expr(const sql_expression* expr, const schema_query_interface* sqi, arraylist* aggregates_and_variables_found)
{
	int error = 0;
	initialize_arraylist(aggregates_and_variables_found, 0);
	find_all_aggregates_and_variables_from_expr_context faavfec = {
		.found = aggregates_and_variables_found,
		.sqi = sqi,
		.error = &error,
	};

	iterate_over_sql_expr(expr, find_all_aggregates_and_variables_from_expr_pre_order_callback, NULL, &faavfec);
	if(error)
		deinitialize_arraylist(aggregates_and_variables_found);

	return error;
}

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

// UNIQUENESS FOR INTERMEDIATES UTILITY

static void get_unique_interim_variable_or_tuple_name_for_logical_query_plan(dstring* interim_variable_name, const char* prefix, uint64_t* interim_var_counter)
{
	init_empty_dstring(interim_variable_name, 0);
	if(!snprintf_dstring(interim_variable_name, "#%s_%"PRIu64, prefix, (*interim_var_counter)++))
		exit(-1);
}

// REFERENCE VISIBLE IN CONSUMER OF lo_p UTILITIES

static int reference_variable_from_consumer_operator(const logical_operator* lo_p, const dstring* varible_name, dstring* varible_unambiguous_name)
{
	if(lo_p == NULL)
		return 0;

	logical_attr_def* lad_p = get_attr_def_by_identifier_from_logical_tuple_def(lo_p->output_def, varible_name);
	if(lad_p != NULL)
	{
		init_empty_dstring(varible_unambiguous_name, 0);
		if(!snprintf_dstring(varible_unambiguous_name, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(lo_p->output_def->name)), printf_dstring_params(&(lad_p->name))))
			exit(-1);
		return 1;
	}

	if(lo_p->parent_plan->parent_operator == NULL)
		return 0;

	// try getting it resolved by the parent operator
	// again parent operator is what created this logical plan of lo_p, so only it's inputs are visible to the consumer of lo_p

	if(lo_p->parent_plan->parent_operator->input_operator != NULL && reference_variable_from_consumer_operator(lo_p->parent_plan->parent_operator->input_operator, varible_name, varible_unambiguous_name))
		return 1;

	if(is_right_input_def_accessible(lo_p->parent_plan->parent_operator->type) && reference_variable_from_consumer_operator(lo_p->parent_plan->parent_operator->right_input_operator, varible_name, varible_unambiguous_name))
		return 1;

	return 0;
}

// ---- helpers used only by split_insert_expression_for_consumer_operator ----

/*
	This function takes in an expression for it's own consumer operator and returns a new sql_expression that can be possibly executed by it's consumer all on it's own, if everything goes well
	The consumer then should check if the expression can be executed by it, by referencing all variables to it's inputs or parents and make sure aggregate functions are absent to ensure that it can simply execute it from incomming tuple
	This function's task is to give out a clone that only has expression that is easily solvable using the producer's lo_p's output_def
*/

// NULL return means error
static sql_expression* split_insert_expression_for_consumer_operator(const sql_expression* input_expr, logical_operator* lo_p, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error);

static sql_expression* split_insert_expression_via_parent_plan(const sql_expression* input_expr, logical_operator* lo_p, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error)
{
	logical_operator* po = lo_p->parent_plan->parent_operator;

	// no outer scope to resolve against : the expression is already as resolved as it can be here,
	// so hand back an owned clone of it unchanged
	if(po == NULL)
		return clone_sql_expr(input_expr, NULL, NULL);

	// po's inputs are the producers now; resolve the expression through them in turn, each step
	// yielding a fresh owned clone that supersedes the previous one
	sql_expression* result = clone_sql_expr(input_expr, NULL, NULL);

	if(po->input_operator != NULL)
	{
		sql_expression* next = split_insert_expression_for_consumer_operator(result, po->input_operator, sqi, interim_var_counter, error);
		delete_clone_sql_expr(result);
		if(*error)
			return NULL;
		result = next;
	}

	if(is_right_input_def_accessible(po->type))
	{
		sql_expression* next = split_insert_expression_for_consumer_operator(result, po->right_input_operator, sqi, interim_var_counter, error);
		delete_clone_sql_expr(result);
		if(*error)
			return NULL;
		result = next;
	}

	return result;
}

// like matching_keys_from_sql_expression_hashmap, but never looks inside an aggregate function call : a
// sub-expression sitting behind an aggregate is left for the aggregation to resolve, not reduced here
struct expr_matcher_skipping_aggregates_context
{
	const schema_query_interface* sqi;
	const hashmap* expr_map;
	arraylist* matching_sub_expr;
	arraylist* matching_expr_map_entries;
};
static traversal_status expr_matcher_skipping_aggregates_pre_order_callback(const sql_expression* expr, void* context)
{
	struct expr_matcher_skipping_aggregates_context* ctx = context;

	// never descend into an aggregate call : its argument is the aggregation's to resolve
	if(expr->type == SQL_FUNCTION_CALL &&
		ctx->sqi->fetch_function_types_by_name(&(expr->func_name), expr->aggregate_mode, ctx->sqi->schema_context) == AGGREGATE_FUNCTION)
		return SKIP_CHILD_ITERATION;

	sql_expression_hashed_entry expr_ent;
	initialize_sql_expression_hashed_entry(&expr_ent, (sql_expression*)expr, 0, 0);
	const sql_expression_hashed_entry* matched_entry = find_equals_in_hashmap(ctx->expr_map, &expr_ent);
	if(matched_entry != NULL)
	{
		if(is_full_arraylist(ctx->matching_sub_expr) && !expand_arraylist(ctx->matching_sub_expr))
			exit(-1);
		push_back_to_arraylist(ctx->matching_sub_expr, expr);
		if(is_full_arraylist(ctx->matching_expr_map_entries) && !expand_arraylist(ctx->matching_expr_map_entries))
			exit(-1);
		push_back_to_arraylist(ctx->matching_expr_map_entries, matched_entry);
	}
	deinitialize_sql_expression_hashed_entry(&expr_ent);

	return (matched_entry != NULL) ? SKIP_CHILD_ITERATION : CONTINUE_ITERATION;
}
static void matching_keys_from_sql_expression_hashmap_skipping_aggregates(const sql_expression* expr, const schema_query_interface* sqi, const hashmap* expr_map, arraylist* matching_sub_expr, arraylist* matching_expr_map_entries)
{
	initialize_arraylist(matching_sub_expr, 0);
	initialize_arraylist(matching_expr_map_entries, 0);
	struct expr_matcher_skipping_aggregates_context ctx = { .sqi = sqi, .expr_map = expr_map, .matching_sub_expr = matching_sub_expr, .matching_expr_map_entries = matching_expr_map_entries };
	iterate_over_sql_expr(expr, expr_matcher_skipping_aggregates_pre_order_callback, NULL, &ctx);
}

// recursively goes for the deepest aggregation and replaces it's input params if they can be completely done with proj_lo_p's input_operator->output_def, note: proj_lo_p must be only a projection operator
// fold_correlated : when set, a variable reachable only by correlation to a parent plan is materialized here
// (used while resolving the argument of an aggregate that this scope computes, so a correlated operand must
// become a pre-aggregation column); when clear, only variables local to proj_lo_p->input_operator are folded
// and a correlated reference is left in place for the consumer to resolve by correlation
static sql_expression* recursive_projection_resolver(const sql_expression* input_expr, logical_operator* proj_lo_p, int fold_correlated, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error)
{
	arraylist aggregates_and_variables;
	(*error) = find_all_aggregates_and_variables_from_expr(input_expr, sqi, &aggregates_and_variables);
	if(*error)
		return NULL;

	cy_uint found_count = get_element_count_arraylist(&aggregates_and_variables);

	// PHASE 1
	// no aggregates, and every variable is produced by proj_lo_p->input_operator : the projection can compute
	// the whole expression on its own, so materialize it as a single (de-duplicated) column of proj_lo_p and
	// hand back a reference "<proj output tuple>.<attr>" to that column
	int has_aggregate = 0;
	int all_variables_referencable = 1;
	for(cy_uint i = 0; i < found_count; i++)
	{
		const sql_expression* found_expr = get_from_front_of_arraylist(&aggregates_and_variables, i);
		if(found_expr->type != SQL_VAR)
		{
			has_aggregate = 1;
			break;
		}
		// a variable is foldable here if this projection's input produces it LOCALLY; a variable reachable only
		// by correlation to a parent plan is foldable only when fold_correlated is set (we are inside an
		// aggregate argument that this scope computes, so a correlated operand must be materialized here)
		int var_foldable;
		if(fold_correlated)
		{
			dstring probe_name;
			var_foldable = reference_variable_from_consumer_operator(proj_lo_p->input_operator, &(found_expr->value), &probe_name);
			if(var_foldable)
				deinit_dstring(&probe_name);
		}
		else
			var_foldable = (get_attr_def_by_identifier_from_logical_tuple_def(proj_lo_p->input_operator->output_def, &(found_expr->value)) != NULL);
		if(!var_foldable)
		{
			all_variables_referencable = 0;
			break;
		}
	}

	if(found_count > 0 && !has_aggregate && all_variables_referencable)
	{
		deinitialize_arraylist(&aggregates_and_variables);

		sql_expression* materialized_expr = clone_sql_expr(input_expr, NULL, NULL);
		sql_expression_hashed_entry* key_entry = get_new_sql_expression_hashed_entry(materialized_expr, 1, 1);
		sql_expression_hashed_entry* found_entry = (sql_expression_hashed_entry*) find_equals_in_hashmap(&(proj_lo_p->projection_exprs), key_entry);
		const logical_attr_def* output_attr;
		if(found_entry != NULL)
		{
			delete_sql_expression_hashed_entry(key_entry); // duplicate : frees materialized_expr too
			output_attr = found_entry->value;
		}
		else
		{
			insert_in_hashmap(&(proj_lo_p->projection_exprs), key_entry);
			dstring minted;
			get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&minted, "attr", interim_var_counter);
			logical_attr_def* new_attr = push_back_new_attr_in_logical_tuple_def(proj_lo_p->output_def, &minted);
			deinit_dstring(&minted);
			new_attr->value = key_entry;
			key_entry->value = new_attr;
			output_attr = new_attr;
		}

		dstring reference_name;
		init_empty_dstring(&reference_name, 0);
		if(!snprintf_dstring(&reference_name, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(proj_lo_p->output_def->name)), printf_dstring_params(&(output_attr->name))))
			exit(-1);
		return new_valued_sql_expr(SQL_VAR, reference_name);
	}

	// PHASE 2
	// build one rewrite list : (original node -> its already-cloned replacement), in the pre-order the nodes
	// will be met during cloning, then splice them all in a single pass with the cloning list helper
	//   - a variable produced by the input      : carry it forward as a projection column, rewrite to it
	//   - a variable the input cannot produce    : leave it (correlated, for an outer scope)
	//   - an aggregate                           : recursively resolve each of its parameters and push the
	//                                              resolved parameter in as it is (no renaming here)

	// upper bound : every level-1 variable, plus every aggregate parameter
	cy_uint max_rewrites = found_count;
	for(cy_uint i = 0; i < found_count; i++)
	{
		const sql_expression* found_expr = get_from_front_of_arraylist(&aggregates_and_variables, i);
		if(found_expr->type != SQL_VAR)
			max_rewrites += get_element_count_arraylist(&(found_expr->param_expr_list));
	}

	arraylist rewrite_nodes;
	arraylist rewrite_clones;
	initialize_arraylist(&rewrite_nodes, max_rewrites);
	initialize_arraylist(&rewrite_clones, max_rewrites);

	for(cy_uint i = 0; i < found_count; i++)
	{
		const sql_expression* found_expr = get_from_front_of_arraylist(&aggregates_and_variables, i);

		if(found_expr->type == SQL_VAR)
		{
			// fold a variable this projection's input produces LOCALLY; a parent-plan (correlated) reference is
			// folded only when fold_correlated is set (inside an aggregate argument this scope computes),
			// otherwise it is left in place to resolve by correlation at the consumer
			dstring referenced_name;
			int var_foldable;
			if(fold_correlated)
				var_foldable = reference_variable_from_consumer_operator(proj_lo_p->input_operator, &(found_expr->value), &referenced_name);
			else
			{
				logical_attr_def* local_attr = get_attr_def_by_identifier_from_logical_tuple_def(proj_lo_p->input_operator->output_def, &(found_expr->value));
				var_foldable = (local_attr != NULL);
				if(var_foldable)
				{
					init_empty_dstring(&referenced_name, 0);
					if(!snprintf_dstring(&referenced_name, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(proj_lo_p->input_operator->output_def->name)), printf_dstring_params(&(local_attr->name))))
						exit(-1);
				}
			}
			if(!var_foldable)
				continue;

			// carry the input column forward as a column of this projection (reusing an identical one if present)
			sql_expression* carry_forward_expr = new_valued_sql_expr(SQL_VAR, referenced_name); // consumes referenced_name
			sql_expression_hashed_entry* key_entry = get_new_sql_expression_hashed_entry(carry_forward_expr, 1, 0);
			sql_expression_hashed_entry* found_entry = (sql_expression_hashed_entry*) find_equals_in_hashmap(&(proj_lo_p->projection_exprs), key_entry);
			const logical_attr_def* output_attr;
			if(found_entry != NULL)
			{
				delete_sql_expression_hashed_entry(key_entry);
				output_attr = found_entry->value;
			}
			else
			{
				insert_in_hashmap(&(proj_lo_p->projection_exprs), key_entry);
				dstring minted;
				get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&minted, "attr", interim_var_counter);
				logical_attr_def* new_attr = push_back_new_attr_in_logical_tuple_def(proj_lo_p->output_def, &minted);
				deinit_dstring(&minted);
				new_attr->value = key_entry;
				key_entry->value = new_attr;
				output_attr = new_attr;
			}

			dstring reference_name;
			init_empty_dstring(&reference_name, 0);
			if(!snprintf_dstring(&reference_name, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(proj_lo_p->output_def->name)), printf_dstring_params(&(output_attr->name))))
				exit(-1);

			if(is_full_arraylist(&rewrite_nodes) && !expand_arraylist(&rewrite_nodes))
				exit(-1);
			push_back_to_arraylist(&rewrite_nodes, found_expr);
			if(is_full_arraylist(&rewrite_clones) && !expand_arraylist(&rewrite_clones))
				exit(-1);
			push_back_to_arraylist(&rewrite_clones, new_valued_sql_expr(SQL_VAR, reference_name)); // consumes reference_name
		}
		else
		{
			// decide whether a correlated operand inside this aggregate's argument may be materialized here: only
			// when the aggregate has a direct argument column local to this scope (so the aggregate genuinely
			// belongs here, with the correlated part passed in). a purely-correlated aggregate has no local column
			// and its correlated operands are left for an outer scope, so it cannot be computed here
			int agg_has_local_direct_column = 0;
			for(cy_uint a = 0; a < get_element_count_arraylist(&(found_expr->param_expr_list)) && !agg_has_local_direct_column; a++)
			{
				const sql_expression* param = get_from_front_of_arraylist(&(found_expr->param_expr_list), a);
				arraylist param_atoms;
				(*error) = find_all_aggregates_and_variables_from_expr(param, sqi, &param_atoms);
				if(*error)
				{
					for(cy_uint k = 0; k < get_element_count_arraylist(&rewrite_clones); k++)
						delete_clone_sql_expr((sql_expression*) get_from_front_of_arraylist(&rewrite_clones, k));
					deinitialize_arraylist(&rewrite_clones);
					deinitialize_arraylist(&rewrite_nodes);
					deinitialize_arraylist(&aggregates_and_variables);
					return NULL;
				}
				for(cy_uint b = 0; b < get_element_count_arraylist(&param_atoms); b++)
				{
					const sql_expression* atom = get_from_front_of_arraylist(&param_atoms, b);
					if(atom->type == SQL_VAR && get_attr_def_by_identifier_from_logical_tuple_def(proj_lo_p->input_operator->output_def, &(atom->value)) != NULL)
					{
						agg_has_local_direct_column = 1;
						break;
					}
				}
				deinitialize_arraylist(&param_atoms);
			}

			// an aggregate : resolve each of its parameters and push the resolved form in place of the parameter
			for(cy_uint a = 0; a < get_element_count_arraylist(&(found_expr->param_expr_list)); a++)
			{
				const sql_expression* param = get_from_front_of_arraylist(&(found_expr->param_expr_list), a);
				sql_expression* resolved_param = recursive_projection_resolver(param, proj_lo_p, agg_has_local_direct_column, sqi, interim_var_counter, error);
				if(*error)
				{
					for(cy_uint k = 0; k < get_element_count_arraylist(&rewrite_clones); k++)
						delete_clone_sql_expr((sql_expression*) get_from_front_of_arraylist(&rewrite_clones, k));
					deinitialize_arraylist(&rewrite_clones);
					deinitialize_arraylist(&rewrite_nodes);
					deinitialize_arraylist(&aggregates_and_variables);
					return NULL;
				}

				if(is_full_arraylist(&rewrite_nodes) && !expand_arraylist(&rewrite_nodes))
					exit(-1);
				push_back_to_arraylist(&rewrite_nodes, param);
				if(is_full_arraylist(&rewrite_clones) && !expand_arraylist(&rewrite_clones))
					exit(-1);
				push_back_to_arraylist(&rewrite_clones, resolved_param);
			}
		}
	}

	deinitialize_arraylist(&aggregates_and_variables);

	// one pass : splice every already-cloned replacement into a clone of input_expr (ownership of each spliced
	// clone passes to the returned tree)
	sql_expression* result = clone_sql_expr_from_pre_ordered_cloning_list(input_expr, &rewrite_nodes, &rewrite_clones);

	deinitialize_arraylist(&rewrite_nodes);
	deinitialize_arraylist(&rewrite_clones);

	return result;
}

// resolves a single aggregate for this aggregation. input_expr is ALWAYS an aggregate function call. if every
// one of its parameters is a plain variable that the aggregation's input already produces (present in
// agg_lo_p->input_operator->output_def), then this aggregate is computable here : it is added as a column of
// this aggregation (reusing an identical one if present) and a reference "<agg output tuple>.<attr>" to it is
// returned. otherwise the aggregate does not belong to this aggregation (e.g. an argument reached only by a
// sub-query's correlation), so an unmodified clone is returned for an outer scope to resolve. no split_insert
// is performed here : the parameters are expected to already be expressed over the input operator
static sql_expression* recursive_aggregate_resolver(const sql_expression* input_expr, logical_operator* agg_lo_p, const schema_query_interface* sqi, uint64_t* interim_var_counter)
{
	// this aggregate is computable here as a whole only if every parameter is already a plain variable produced
	// by the aggregation's input
	int all_params_local = 1;
	for(cy_uint a = 0; a < get_element_count_arraylist(&(input_expr->param_expr_list)); a++)
	{
		const sql_expression* param = get_from_front_of_arraylist(&(input_expr->param_expr_list), a);
		if(param->type != SQL_VAR || get_attr_def_by_identifier_from_logical_tuple_def(agg_lo_p->input_operator->output_def, &(param->value)) == NULL)
		{
			all_params_local = 0;
			break;
		}
	}

	// not computable here as a whole, but a NESTED aggregate inside a parameter may belong to this scope (e.g. a
	// pure-outer aggregate reached from a correlated sub-query, nested inside an aggregate that belongs lower).
	// lift every such nested aggregate here, and leave the outer aggregate (and its variables) for a lower scope
	if(!all_params_local)
	{
		arraylist rewrite_nodes;
		arraylist rewrite_clones;
		initialize_arraylist(&rewrite_nodes, 0);
		initialize_arraylist(&rewrite_clones, 0);

		for(cy_uint a = 0; a < get_element_count_arraylist(&(input_expr->param_expr_list)); a++)
		{
			const sql_expression* param = get_from_front_of_arraylist(&(input_expr->param_expr_list), a);
			arraylist param_atoms;
			if(find_all_aggregates_and_variables_from_expr(param, sqi, &param_atoms)) // on error, fall back to an unmodified clone; the caller's final check surfaces it
			{
				for(cy_uint k = 0; k < get_element_count_arraylist(&rewrite_clones); k++)
					delete_clone_sql_expr((sql_expression*) get_from_front_of_arraylist(&rewrite_clones, k));
				deinitialize_arraylist(&rewrite_clones);
				deinitialize_arraylist(&rewrite_nodes);
				return clone_sql_expr(input_expr, NULL, NULL);
			}
			for(cy_uint b = 0; b < get_element_count_arraylist(&param_atoms); b++)
			{
				const sql_expression* atom = get_from_front_of_arraylist(&param_atoms, b);
				if(atom->type == SQL_VAR)
					continue; // a variable is left as-is for the outer scope
				// a nested aggregate : resolve it against this scope (registers it here if it belongs here,
				// otherwise this recursion itself leaves / lifts within it)
				sql_expression* resolved_atom = recursive_aggregate_resolver(atom, agg_lo_p, sqi, interim_var_counter);
				if(is_full_arraylist(&rewrite_nodes) && !expand_arraylist(&rewrite_nodes))
					exit(-1);
				push_back_to_arraylist(&rewrite_nodes, atom);
				if(is_full_arraylist(&rewrite_clones) && !expand_arraylist(&rewrite_clones))
					exit(-1);
				push_back_to_arraylist(&rewrite_clones, resolved_atom);
			}
			deinitialize_arraylist(&param_atoms);
		}

		sql_expression* result = clone_sql_expr_from_pre_ordered_cloning_list(input_expr, &rewrite_nodes, &rewrite_clones);
		deinitialize_arraylist(&rewrite_nodes);
		deinitialize_arraylist(&rewrite_clones);
		return result;
	}

	// add this aggregate as a column of the aggregation, reusing an identical one if present
	sql_expression* new_aggregate = clone_sql_expr(input_expr, NULL, NULL);
	sql_expression_hashed_entry* key_entry = get_new_sql_expression_hashed_entry(new_aggregate, 1, 1);
	sql_expression_hashed_entry* found_entry = (sql_expression_hashed_entry*) find_equals_in_hashmap(&(agg_lo_p->agg_info.aggregate_function_exprs), key_entry);
	const logical_attr_def* output_attr;
	if(found_entry != NULL)
	{
		delete_sql_expression_hashed_entry(key_entry);
		output_attr = found_entry->value;
	}
	else
	{
		insert_in_hashmap(&(agg_lo_p->agg_info.aggregate_function_exprs), key_entry);
		dstring minted;
		get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&minted, "attr", interim_var_counter);
		logical_attr_def* new_attr = push_back_new_attr_in_logical_tuple_def(agg_lo_p->output_def, &minted);
		deinit_dstring(&minted);
		new_attr->value = key_entry;
		key_entry->value = new_attr;
		output_attr = new_attr;
	}

	dstring reference_name;
	init_empty_dstring(&reference_name, 0);
	if(!snprintf_dstring(&reference_name, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(agg_lo_p->output_def->name)), printf_dstring_params(&(output_attr->name))))
		exit(-1);
	return new_valued_sql_expr(SQL_VAR, reference_name);
}

static sql_expression* split_insert_expression_for_consumer_operator(const sql_expression* input_expr, logical_operator* lo_p, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error)
{
	switch(lo_p->type)
	{
		// case 0
		// is pass through but does not allow adding any attributes to this operator
		case DISTINCT_LOGI_OP :
		{
			// a pass-through operator's schema mirrors its input's schema; delegate to the single input operator
			sql_expression* cloned = split_insert_expression_for_consumer_operator(input_expr, lo_p->input_operator, sqi, interim_var_counter, error);
			if(*error)
				return NULL;

			// if new attributes were added to input operator, we can not let them propogated
			if(get_attrs_count_in_logical_tuple_def(lo_p->output_def) != get_attrs_count_in_logical_tuple_def(lo_p->input_operator->output_def))
			{
				(*error) = LOGICAL_PLAN_UNCOMPUTABLE_INTERMEDIATE;
				return NULL;
			}

			// the delegate resolved against the input's output namespace; since this pass-through mirrors its
			// input 1:1, rewrite every variable that names an input output column to the same-position column
			// of THIS operator's own output, so the returned clone is solvable from lo_p's own output_def
			{
				arraylist passed_sub_exprs;
				arraylist passed_attrs;
				matching_attrs_from_logical_tuple_def(cloned, lo_p->input_operator->output_def, &passed_sub_exprs, &passed_attrs);

				dstring* passed_names = malloc(sizeof(dstring) * get_element_count_arraylist(&passed_attrs));
				for(cy_uint i = 0; i < get_element_count_arraylist(&passed_attrs); i++)
				{
					const logical_attr_def* in_attr = get_from_front_of_arraylist(&passed_attrs, i);
					const logical_attr_def* out_attr = get_attr_def_by_position_from_logical_tuple_def(lo_p->output_def, in_attr->position_index);
					init_empty_dstring(&passed_names[i], 0);
					if(!snprintf_dstring(&passed_names[i], printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(lo_p->output_def->name)), printf_dstring_params(&(out_attr->name))))
						exit(-1);
				}

				sql_expression* requalified = clone_sql_expr_from_pre_ordered_naming_list(cloned, &passed_sub_exprs, passed_names);
				delete_clone_sql_expr(cloned);
				cloned = requalified;

				for(cy_uint i = 0; i < get_element_count_arraylist(&passed_attrs); i++)
					deinit_dstring(&passed_names[i]);
				free(passed_names);
				deinitialize_arraylist(&passed_sub_exprs);
				deinitialize_arraylist(&passed_attrs);
			}

			return cloned;
		}

		// case 1
		// acts like source, but you first resolve variables here at this level
		// and then propogates it upwards
		case RENAME_LOGI_OP :
		{
			// resolve all variables at this level first
			// these are out source boundary operators, so if you can resolve them from this operators outputs we are done
			arraylist matching_sub_exprs;
			arraylist matching_attrs;
			matching_attrs_from_logical_tuple_def(input_expr, lo_p->output_def, &matching_sub_exprs, &matching_attrs);

			// get matching attr names list
			dstring* matching_attrs_names = malloc(sizeof(dstring) * get_element_count_arraylist(&matching_attrs));
			for(cy_uint i = 0; i < get_element_count_arraylist(&matching_attrs); i++)
			{
				init_empty_dstring(&matching_attrs_names[i], 0);
				if(!snprintf_dstring(&matching_attrs_names[i], printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(lo_p->output_def->name)), printf_dstring_params(&(((const logical_attr_def*)get_from_front_of_arraylist(&matching_attrs, i))->name))))
					exit(-1);
			}

			// construct cloned_expr
			sql_expression* cloned_expr = clone_sql_expr_from_pre_ordered_naming_list(input_expr, &matching_sub_exprs, matching_attrs_names);

			// destroy matching names
			for(cy_uint i = 0; i < get_element_count_arraylist(&matching_attrs); i++)
				deinit_dstring(&matching_attrs_names[i]);
			free(matching_attrs_names);

			deinitialize_arraylist(&matching_sub_exprs);
			deinitialize_arraylist(&matching_attrs);

			{
				// a pass-through operator's schema mirrors its input's schema; delegate to the single input operator
				sql_expression* cloned_expr1 = split_insert_expression_for_consumer_operator(cloned_expr, lo_p->input_operator, sqi, interim_var_counter, error);
				if(*error)
					return NULL;
				delete_clone_sql_expr(cloned_expr);
				cloned_expr = cloned_expr1;
			}

			// now you can add in additional attributes if needed
			// if new attributes were added to input operator reflect them here
			for(cy_uint i = get_attrs_count_in_logical_tuple_def(lo_p->output_def); i < get_attrs_count_in_logical_tuple_def(lo_p->input_operator->output_def); i++)
				push_back_new_attr_in_logical_tuple_def(lo_p->output_def, &(get_attr_def_by_position_from_logical_tuple_def(lo_p->input_operator->output_def, i)->name));

			// the delegate resolved against the input's output namespace; since this operator mirrors its
			// input 1:1, rewrite every variable that names an input output column to the same-position column
			// of THIS operator's own output, so the returned clone is solvable from lo_p's own output_def
			{
				arraylist passed_sub_exprs;
				arraylist passed_attrs;
				matching_attrs_from_logical_tuple_def(cloned_expr, lo_p->input_operator->output_def, &passed_sub_exprs, &passed_attrs);

				dstring* passed_names = malloc(sizeof(dstring) * get_element_count_arraylist(&passed_attrs));
				for(cy_uint i = 0; i < get_element_count_arraylist(&passed_attrs); i++)
				{
					const logical_attr_def* in_attr = get_from_front_of_arraylist(&passed_attrs, i);
					const logical_attr_def* out_attr = get_attr_def_by_position_from_logical_tuple_def(lo_p->output_def, in_attr->position_index);
					init_empty_dstring(&passed_names[i], 0);
					if(!snprintf_dstring(&passed_names[i], printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(lo_p->output_def->name)), printf_dstring_params(&(out_attr->name))))
						exit(-1);
				}

				sql_expression* requalified = clone_sql_expr_from_pre_ordered_naming_list(cloned_expr, &passed_sub_exprs, passed_names);
				delete_clone_sql_expr(cloned_expr);
				cloned_expr = requalified;

				for(cy_uint i = 0; i < get_element_count_arraylist(&passed_attrs); i++)
					deinit_dstring(&passed_names[i]);
				free(passed_names);
				deinitialize_arraylist(&passed_sub_exprs);
				deinitialize_arraylist(&passed_attrs);
			}

			// return final cloned_expr
			return cloned_expr;
		}

		// case 2
		// pass through cases make a new variable name if resolved and lets it flow through by inserting it as new name in the output on success from its parents
		case SELECTION_LOGI_OP :
		case OFFSET_LOGI_OP :
		case LIMIT_LOGI_OP :
		case SORT_LOGI_OP :
		{
			// a pass-through operator's schema mirrors its input's schema; delegate to the single input operator
			sql_expression* cloned = split_insert_expression_for_consumer_operator(input_expr, lo_p->input_operator, sqi, interim_var_counter, error);
			if(*error)
				return NULL;

			// if new attributes were added to input operator reflect them here
			for(cy_uint i = get_attrs_count_in_logical_tuple_def(lo_p->output_def); i < get_attrs_count_in_logical_tuple_def(lo_p->input_operator->output_def); i++)
				push_back_new_attr_in_logical_tuple_def(lo_p->output_def, &(get_attr_def_by_position_from_logical_tuple_def(lo_p->input_operator->output_def, i)->name));

			// the delegate resolved against the input's output namespace; since this pass-through mirrors its
			// input 1:1, rewrite every variable that names an input output column to the same-position column
			// of THIS operator's own output, so the returned clone is solvable from lo_p's own output_def
			{
				arraylist passed_sub_exprs;
				arraylist passed_attrs;
				matching_attrs_from_logical_tuple_def(cloned, lo_p->input_operator->output_def, &passed_sub_exprs, &passed_attrs);

				dstring* passed_names = malloc(sizeof(dstring) * get_element_count_arraylist(&passed_attrs));
				for(cy_uint i = 0; i < get_element_count_arraylist(&passed_attrs); i++)
				{
					const logical_attr_def* in_attr = get_from_front_of_arraylist(&passed_attrs, i);
					const logical_attr_def* out_attr = get_attr_def_by_position_from_logical_tuple_def(lo_p->output_def, in_attr->position_index);
					init_empty_dstring(&passed_names[i], 0);
					if(!snprintf_dstring(&passed_names[i], printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(lo_p->output_def->name)), printf_dstring_params(&(out_attr->name))))
						exit(-1);
				}

				sql_expression* requalified = clone_sql_expr_from_pre_ordered_naming_list(cloned, &passed_sub_exprs, passed_names);
				delete_clone_sql_expr(cloned);
				cloned = requalified;

				for(cy_uint i = 0; i < get_element_count_arraylist(&passed_attrs); i++)
					deinit_dstring(&passed_names[i]);
				free(passed_names);
				deinitialize_arraylist(&passed_sub_exprs);
				deinitialize_arraylist(&passed_attrs);
			}

			return cloned;
		}

		// case 3
		case TABLE_SCAN_LOGI_OP :
		case SUB_QUERY_SCAN_LOGI_OP :
		case CTE_SCAN_LOGI_OP :
		// case 4
		case INNER_JOIN_LOGI_OP :
		case LEFT_JOIN_LOGI_OP :
		case RIGHT_JOIN_LOGI_OP :
		case FULL_JOIN_LOGI_OP :
		case SEMI_JOIN_LOGI_OP :
		case ANTI_JOIN_LOGI_OP :
		// case 5
		case LATERAL_MATCHER_LOGI_OP :
		case LATERAL_LEFT_JOIN_LOGI_OP :
		case LATERAL_INNER_JOIN_LOGI_OP :
		// case 6
		case UNION_LOGI_OP :
		case INTERSECT_LOGI_OP :
		case EXCEPT_LOGI_OP : // for set operators you can not extend it, and there is also no scope of looking variables up before it's execution, hence they act like source operators
		{
			// these are out source boundary operators, so if you can resolve them from this operators outputs we are done
			arraylist matching_sub_exprs;
			arraylist matching_attrs;
			matching_attrs_from_logical_tuple_def(input_expr, lo_p->output_def, &matching_sub_exprs, &matching_attrs);

			// get matching attr names list
			dstring* matching_attrs_names = malloc(sizeof(dstring) * get_element_count_arraylist(&matching_attrs));
			for(cy_uint i = 0; i < get_element_count_arraylist(&matching_attrs); i++)
			{
				init_empty_dstring(&matching_attrs_names[i], 0);
				if(!snprintf_dstring(&matching_attrs_names[i], printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(lo_p->output_def->name)), printf_dstring_params(&(((const logical_attr_def*)get_from_front_of_arraylist(&matching_attrs, i))->name))))
					exit(-1);
			}

			// construct cloned_expr
			sql_expression* cloned_expr = clone_sql_expr_from_pre_ordered_naming_list(input_expr, &matching_sub_exprs, matching_attrs_names);

			// destroy matching names
			for(cy_uint i = 0; i < get_element_count_arraylist(&matching_attrs); i++)
				deinit_dstring(&matching_attrs_names[i]);
			free(matching_attrs_names);

			deinitialize_arraylist(&matching_sub_exprs);
			deinitialize_arraylist(&matching_attrs);

			// what ever is left could be expressions/variables from parent plan
			sql_expression* cloned_expr1 = split_insert_expression_via_parent_plan(cloned_expr, lo_p, sqi, interim_var_counter, error);
			delete_clone_sql_expr(cloned_expr);
			if(*error)
				return NULL;

			// return final cloned expr
			return cloned_expr1;
		}

		// case 7
		case PROJECTION_LOGI_OP :
		{
			sql_expression* cloned_expr = split_insert_expression_for_consumer_operator(input_expr, lo_p->input_operator, sqi, interim_var_counter, error);
			if(*error)
				return NULL;

			// reduce the expression to columns this projection already computes, but only for sub-expressions
			// that are not behind an aggregate call (an aggregate's own argument is the aggregation's to resolve)
			{
				arraylist matching_sub_exprs;
				arraylist matching_expr_map_entries;
				matching_keys_from_sql_expression_hashmap_skipping_aggregates(cloned_expr, sqi, &(lo_p->projection_exprs), &matching_sub_exprs, &matching_expr_map_entries);

				dstring* matching_expr_map_entry_names = malloc(sizeof(dstring) * get_element_count_arraylist(&matching_expr_map_entries));
				for(cy_uint i = 0; i < get_element_count_arraylist(&matching_expr_map_entries); i++)
				{
					const logical_attr_def* computed_attr = ((const sql_expression_hashed_entry*)get_from_front_of_arraylist(&matching_expr_map_entries, i))->value;
					init_empty_dstring(&matching_expr_map_entry_names[i], 0);
					if(!snprintf_dstring(&matching_expr_map_entry_names[i], printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(lo_p->output_def->name)), printf_dstring_params(&(computed_attr->name))))
						exit(-1);
				}

				sql_expression* cloned_expr1 = clone_sql_expr_from_pre_ordered_naming_list(cloned_expr, &matching_sub_exprs, matching_expr_map_entry_names);
				delete_clone_sql_expr(cloned_expr);
				cloned_expr = cloned_expr1;

				for(cy_uint i = 0; i < get_element_count_arraylist(&matching_expr_map_entries); i++)
					deinit_dstring(&matching_expr_map_entry_names[i]);
				free(matching_expr_map_entry_names);

				deinitialize_arraylist(&matching_sub_exprs);
				deinitialize_arraylist(&matching_expr_map_entries);
			}

			// finally, always resolve the (remaining) expression through this projection
			sql_expression* resolved_expr = recursive_projection_resolver(cloned_expr, lo_p, 0, sqi, interim_var_counter, error);
			delete_clone_sql_expr(cloned_expr);
			if(*error)
				return NULL;

			return resolved_expr;
		}

		// case 8
		case AGGREGATION_LOGI_OP :
		{
			sql_expression* cloned_expr = split_insert_expression_for_consumer_operator(input_expr, lo_p->input_operator, sqi, interim_var_counter, error);
			if(*error)
				return NULL;

			// (1) resolve every level-1 aggregate : the aggregate resolver adds it as a column of this
			// aggregation and rewrites it, or leaves it for an outer scope. a bare variable left at level 1 is
			// not a group-by key and is left untouched to be caught as unresolved by the consumer
			{
				arraylist aggregates_and_variables;
				(*error) = find_all_aggregates_and_variables_from_expr(cloned_expr, sqi, &aggregates_and_variables);
				if(*error)
				{
					delete_clone_sql_expr(cloned_expr);
					return NULL;
				}

				cy_uint found_count = get_element_count_arraylist(&aggregates_and_variables);

				arraylist rewrite_nodes;
				arraylist rewrite_clones;
				initialize_arraylist(&rewrite_nodes, found_count);
				initialize_arraylist(&rewrite_clones, found_count);

				for(cy_uint i = 0; i < found_count; i++)
				{
					const sql_expression* found_expr = get_from_front_of_arraylist(&aggregates_and_variables, i);
					if(found_expr->type == SQL_VAR)
						continue;

					sql_expression* resolved_aggregate = recursive_aggregate_resolver(found_expr, lo_p, sqi, interim_var_counter);

					if(is_full_arraylist(&rewrite_nodes) && !expand_arraylist(&rewrite_nodes))
						exit(-1);
					push_back_to_arraylist(&rewrite_nodes, found_expr);
					if(is_full_arraylist(&rewrite_clones) && !expand_arraylist(&rewrite_clones))
						exit(-1);
					push_back_to_arraylist(&rewrite_clones, resolved_aggregate);
				}

				sql_expression* cloned_expr1 = clone_sql_expr_from_pre_ordered_cloning_list(cloned_expr, &rewrite_nodes, &rewrite_clones);
				delete_clone_sql_expr(cloned_expr);
				cloned_expr = cloned_expr1;

				deinitialize_arraylist(&rewrite_nodes);
				deinitialize_arraylist(&rewrite_clones);
				deinitialize_arraylist(&aggregates_and_variables);
			}

			// (2) replace every group-by key reference with a reference to the key column this aggregation
			// produces : "<this output tuple>.<key attr>" (done before resolving aggregates)
			{
				arraylist matching_sub_exprs;
				arraylist matching_key_entries;
				matching_keys_from_sql_expression_hashmap(cloned_expr, &(lo_p->agg_info.key_exprs), &matching_sub_exprs, &matching_key_entries);

				dstring* matching_key_names = malloc(sizeof(dstring) * get_element_count_arraylist(&matching_key_entries));
				for(cy_uint i = 0; i < get_element_count_arraylist(&matching_key_entries); i++)
				{
					const logical_attr_def* key_attr = ((const sql_expression_hashed_entry*)get_from_front_of_arraylist(&matching_key_entries, i))->value;
					init_empty_dstring(&matching_key_names[i], 0);
					if(!snprintf_dstring(&matching_key_names[i], printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(lo_p->output_def->name)), printf_dstring_params(&(key_attr->name))))
						exit(-1);
				}

				sql_expression* cloned_expr1 = clone_sql_expr_from_pre_ordered_naming_list(cloned_expr, &matching_sub_exprs, matching_key_names);
				delete_clone_sql_expr(cloned_expr);
				cloned_expr = cloned_expr1;

				for(cy_uint i = 0; i < get_element_count_arraylist(&matching_key_entries); i++)
					deinit_dstring(&matching_key_names[i]);
				free(matching_key_names);
				deinitialize_arraylist(&matching_sub_exprs);
				deinitialize_arraylist(&matching_key_entries);
			}

			// (3) replace every sub-expression already computed as an aggregate of this aggregation (e.g. added
			// while resolving an earlier output expression) with a reference to the column it produces
			{
				arraylist matching_sub_exprs;
				arraylist matching_agg_entries;
				matching_keys_from_sql_expression_hashmap(cloned_expr, &(lo_p->agg_info.aggregate_function_exprs), &matching_sub_exprs, &matching_agg_entries);

				dstring* matching_agg_names = malloc(sizeof(dstring) * get_element_count_arraylist(&matching_agg_entries));
				for(cy_uint i = 0; i < get_element_count_arraylist(&matching_agg_entries); i++)
				{
					const logical_attr_def* agg_attr = ((const sql_expression_hashed_entry*)get_from_front_of_arraylist(&matching_agg_entries, i))->value;
					init_empty_dstring(&matching_agg_names[i], 0);
					if(!snprintf_dstring(&matching_agg_names[i], printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(lo_p->output_def->name)), printf_dstring_params(&(agg_attr->name))))
						exit(-1);
				}

				sql_expression* cloned_expr1 = clone_sql_expr_from_pre_ordered_naming_list(cloned_expr, &matching_sub_exprs, matching_agg_names);
				delete_clone_sql_expr(cloned_expr);
				cloned_expr = cloned_expr1;

				for(cy_uint i = 0; i < get_element_count_arraylist(&matching_agg_entries); i++)
					deinit_dstring(&matching_agg_names[i]);
				free(matching_agg_names);
				deinitialize_arraylist(&matching_sub_exprs);
				deinitialize_arraylist(&matching_agg_entries);
			}

			return cloned_expr;
		}
	}

	return NULL;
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
		case SUB_QUERY_SCAN_LOGI_OP :
		{
			lo_p->sub_query = NULL;
			break;
		}
		case CTE_SCAN_LOGI_OP :
		{
			lo_p->cte = NULL;
			break;
		}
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
			initialize_sql_expression_hashmap(&(lo_p->agg_info.key_exprs), 10);
			initialize_sql_expression_hashmap(&(lo_p->agg_info.aggregate_function_exprs), 10);
			break;
		}
		case SORT_LOGI_OP :
		{
			initialize_arraylist(&(lo_p->sort_key_attrs), 10);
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
		case LATERAL_MATCHER_LOGI_OP :
		{
			lo_p->lateral_sub_query = NULL;
			break;
		}
		case LATERAL_LEFT_JOIN_LOGI_OP :
		case LATERAL_INNER_JOIN_LOGI_OP :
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
	lo_p->plan_index = get_element_count_arraylist(&(parent_plan->operators));

	lo_p->physical_execution_algorithm = 0;

	// every operator belongs to its plan; keep it there so teardown frees it
	if(is_full_arraylist(&(parent_plan->operators)) && !expand_arraylist(&(parent_plan->operators)))
		exit(-1);
	push_back_to_arraylist(&(parent_plan->operators), lo_p);

	return lo_p;
}

static void fix_ordering_for_logical_plan(logical_plan* lp_p)
{
	arraylist new_ordered_operators;
	initialize_arraylist(&new_ordered_operators, get_element_count_arraylist(&(lp_p->operators)));

	logical_operator* lo_p = lp_p->output_operator;

	while(lo_p != NULL)
	{
		if(lo_p->right_input_operator == NULL)
		{
			push_front_to_arraylist(&new_ordered_operators, lo_p);
			lo_p = lo_p->left_input_operator;
		}
		else
		{
			logical_operator* pred = lo_p->right_input_operator;
			while(pred->left_input_operator != NULL && pred->left_input_operator != lo_p)
				pred = pred->left_input_operator;
			if(pred->left_input_operator == NULL)
			{
				push_front_to_arraylist(&new_ordered_operators, lo_p);
				pred->left_input_operator = lo_p;
				lo_p = lo_p->right_input_operator;
			}
			else
			{
				pred->left_input_operator = NULL;
				lo_p = lo_p->left_input_operator;
			}
		}
	}

	deinitialize_arraylist(&(lp_p->operators));
	lp_p->operators = new_ordered_operators;

	for(cy_uint i = 0; i < get_element_count_arraylist(&(lp_p->operators)); i++)
		((logical_operator*) get_from_front_of_arraylist(&(lp_p->operators), i))->plan_index = i;
}

static logical_plan* find_cte_by_cte_name_from_current_plan(logical_plan* curr_lp_p, const dstring* cte_name)
{
	logical_plan* cte_found = (logical_plan*) find_equals_in_hashmap(&(curr_lp_p->cte_queries), &cte_name); // hinges on the fact that name is first attribute in cte struct
	if(cte_found != NULL)
		return cte_found;

	if(curr_lp_p->cte_stack != NULL)
		return find_cte_by_cte_name_from_current_plan(curr_lp_p->cte_stack, cte_name);

	return NULL;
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

// every return split_insert gets passed to here so that we can know if it is safe to put in where join-on, group by or any other clause
// here lo_p is the operator that is going to accept this as expression inside of it
// the returned clone from split_insert is executable by lo_p only if it contains no level-1 aggregate
// function calls and every one of its variables resolves to an output of lo_p's own input operator(s)
static int has_no_1_level_aggregates_and_has_only_accessible_variables(const sql_expression* cloned_expr, logical_operator* lo_p, const schema_query_interface* sqi, logical_plan_error* error)
{
	arraylist found;
	(*error) = find_all_aggregates_and_variables_from_expr(cloned_expr, sqi, &found);
	if(*error)
		return 0;

	int ok = 1;
	for(cy_uint i = 0; i < get_element_count_arraylist(&found); i++)
	{
		const sql_expression* node = get_from_front_of_arraylist(&found, i);

		// a level-1 aggregate cannot be computed by a non-aggregation operator
		if(node->type != SQL_VAR)
		{
			(*error) = LOGICAL_PLAN_UNCOMPUTABLE_INTERMEDIATE;
			ok = 0;
			break;
		}

		// the variable must be produced by one of lo_p's inputs
		dstring varible_unambiguous_name;
		if(reference_variable_from_consumer_operator(lo_p->input_operator, &(node->value), &varible_unambiguous_name)
		 || (is_right_input_def_accessible(lo_p->type) && reference_variable_from_consumer_operator(lo_p->right_input_operator, &(node->value), &varible_unambiguous_name)))
		{
			deinit_dstring(&varible_unambiguous_name);
			continue;
		}

		(*error) = LOGICAL_PLAN_UNIDENTIFIED_INTERMEDIATE;
		ok = 0;
		break;
	}

	deinitialize_arraylist(&found);
	return ok;
}

// true if expr has at least one level-1 aggregate function call : a query with no GROUP BY that still
// references aggregates needs an implicit (keyless) aggregation inserted for them to be computed
static int expression_has_1_level_aggregate(const sql_expression* expr, const schema_query_interface* sqi, logical_plan_error* error)
{
	arraylist found;
	(*error) = find_all_aggregates_and_variables_from_expr(expr, sqi, &found);
	if(*error)
		return 0;

	int has = 0;
	for(cy_uint i = 0; i < get_element_count_arraylist(&found); i++)
	{
		if(((const sql_expression*)get_from_front_of_arraylist(&found, i))->type != SQL_VAR)
		{
			has = 1;
			break;
		}
	}

	deinitialize_arraylist(&found);
	return has;
}

static logical_operator* process_logical_planning_for_dql(const sql_dql* dql, logical_plan* lp_p, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error);

// iterate over all the operators in the logical plan and populate and plan their sub query plans for lp_p
static void plan_sub_queries_of_logical_plan(logical_plan* lp_p, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error);
static void plan_sub_query(sql_dql* sub_query, logical_operator* parent_operator, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error);

static void plan_sub_queries_of_expression(const sql_expression* expr, logical_operator* parent_operator, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error)
{
	if(expr == NULL) // e.g. a cross join carries no ON expression
		return;

	// fetch all sub queries from the expression
	arraylist sub_queries;
	initialize_arraylist(&sub_queries, 0);
	collect_all_sub_queries_from_expr(expr, &sub_queries);

	for(cy_uint i = 0 ; i < get_element_count_arraylist(&sub_queries); i++)
	{
		sql_dql* sub_query = (sql_dql*) get_from_front_of_arraylist(&sub_queries, i);
		if(sub_query->logical_plan != NULL) // idempotent : this sub-query already has a logical plan bound, skip it
			continue;

		plan_sub_query(sub_query, parent_operator, sqi, interim_var_counter, error);
		if((*error) != LOGICAL_PLAN_SUCCESS)
			break;
	}

	deinitialize_arraylist(&sub_queries);
}

static void plan_cte(sql_cte* cte, logical_plan* parent_lp_p, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error)
{
	logical_plan* lp_p = get_new_default_logical_plan();
	lp_p->cte_ref = cte;
	insert_in_hashmap(&(parent_lp_p->cte_queries), lp_p);

	// process CTEs first
	lp_p->cte_stack = parent_lp_p; // sub query is allowed to use parent query's CTEs
	for(cy_uint i = 0; i < get_element_count_arraylist(&(cte->dql_query->with_ctes)); i++)
	{
		plan_cte((sql_cte*) get_from_front_of_arraylist(&(cte->dql_query->with_ctes), i), lp_p, sqi, interim_var_counter, error);
		if((*error) != LOGICAL_PLAN_SUCCESS)
			return;
	}

	lp_p->parent_operator = NULL; // CTE refers no parent query variables

	switch(cte->cte_type)
	{
		case CTE_DQL :
		{
			lp_p->output_operator = process_logical_planning_for_dql(cte->dql_query, lp_p, sqi, interim_var_counter, error); // uses the interim_var_counter form the parent query
			if((*error) != LOGICAL_PLAN_SUCCESS)
				return;

			break;
		}
		case CTE_DML :
		{
			(*error) = LOGICAL_PLAN_UNSUPPORTED_QUERY;
			return;
		}
	}

	// append a rename over the CTE body so the CTE exposes the intended column names
	logical_operator* rename_op = get_new_logical_operator(RENAME_LOGI_OP, get_new_logical_tuple_def(&(cte->cte_name), get_attrs_count_in_logical_tuple_def(lp_p->output_operator->output_def)), lp_p);
	rename_op->input_operator = lp_p->output_operator;
	if(is_empty_arraylist(&(cte->cte_column_names)))
		push_back_all_from_logical_tuple_def(rename_op->output_def, lp_p->output_operator->output_def, 0);
	else if(get_element_count_arraylist(&(cte->cte_column_names)) == get_attrs_count_in_logical_tuple_def(lp_p->output_operator->output_def))
	{
		for(cy_uint i = 0; i < get_element_count_arraylist(&(cte->cte_column_names)); i++)
			push_back_new_attr_in_logical_tuple_def(rename_op->output_def, get_from_front_of_arraylist(&(cte->cte_column_names), i));
	}
	else
	{
		(*error) = LOGICAL_PLAN_INTERMEDIATE_ATTRIBUTE_COUNT_MISMATCH;
		return;
	}
	lp_p->output_operator = rename_op;

	fix_ordering_for_logical_plan(lp_p);

	plan_sub_queries_of_logical_plan(lp_p, sqi, interim_var_counter, error);
	if((*error) != LOGICAL_PLAN_SUCCESS)
		return;

	cte->dql_query->logical_plan = lp_p;
}

static void plan_sub_query(sql_dql* sub_query, logical_operator* parent_operator, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error)
{
	if(sub_query->logical_plan != NULL) // idempotent : this sub-query already has a logical plan bound, skip it
		return;

	logical_plan* lp_p = get_new_default_logical_plan();
	if(is_full_arraylist(&(parent_operator->parent_plan->sub_queries)) && !expand_arraylist(&(parent_operator->parent_plan->sub_queries)))
		exit(-1);
	push_back_to_arraylist(&(parent_operator->parent_plan->sub_queries), lp_p);

	// process CTEs first
	lp_p->cte_stack = parent_operator->parent_plan; // sub query is allowed to use parent query's CTEs
	for(cy_uint i = 0; i < get_element_count_arraylist(&(sub_query->with_ctes)); i++)
	{
		plan_cte((sql_cte*) get_from_front_of_arraylist(&(sub_query->with_ctes), i), lp_p, sqi, interim_var_counter, error);
		if((*error) != LOGICAL_PLAN_SUCCESS)
			return;
	}

	lp_p->parent_operator = parent_operator;

	lp_p->output_operator = process_logical_planning_for_dql(sub_query, lp_p, sqi, interim_var_counter, error); // uses the interim_var_counter form the parent query
	if((*error) != LOGICAL_PLAN_SUCCESS)
		return;
	fix_ordering_for_logical_plan(lp_p);

	plan_sub_queries_of_logical_plan(lp_p, sqi, interim_var_counter, error);
	if((*error) != LOGICAL_PLAN_SUCCESS)
		return;

	sub_query->logical_plan = lp_p; // bind this sub-query's dql to its own plan here, in its owner, after it is fully built
}

static void plan_sub_queries_of_logical_plan(logical_plan* lp_p, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error)
{
	cy_uint sub_queries_before_pass;
	do
	{
		sub_queries_before_pass = get_element_count_arraylist(&(lp_p->sub_queries));
		for(cy_uint oi = 0; oi < get_element_count_arraylist(&(lp_p->operators)); oi++)
		{
			logical_operator* swp = (logical_operator*) get_from_front_of_arraylist(&(lp_p->operators), oi);
			switch(swp->type)
			{
				case SUB_QUERY_SCAN_LOGI_OP :
				{
					if(swp->sub_query != NULL)
					{
						plan_sub_query(swp->sub_query, swp, sqi, interim_var_counter, error);
						if((*error))
							return ;
					}
					break;
				}
				case PROJECTION_LOGI_OP :
				{
					for(cy_uint k = 0; k < get_attrs_count_in_logical_tuple_def(swp->output_def); k++)
					{
						sql_expression_hashed_entry* he = (sql_expression_hashed_entry*) get_attr_def_by_position_from_logical_tuple_def(swp->output_def, k)->value;
						if(he != NULL && he->key_expr != NULL)
						{
							plan_sub_queries_of_expression(he->key_expr, swp, sqi, interim_var_counter, error);
							if((*error))
								return ;
						}
					}
					break;
				}
				case SELECTION_LOGI_OP :
				{
					plan_sub_queries_of_expression(swp->selection_expr, swp, sqi, interim_var_counter, error);
					if((*error))
						return ;
					break;
				}
				case OFFSET_LOGI_OP :
				case LIMIT_LOGI_OP :
				{
					plan_sub_queries_of_expression(swp->count_expr, swp, sqi, interim_var_counter, error);
					if((*error))
						return ;
					break;
				}
				case INNER_JOIN_LOGI_OP :
				case LEFT_JOIN_LOGI_OP :
				case RIGHT_JOIN_LOGI_OP :
				case FULL_JOIN_LOGI_OP :
				case SEMI_JOIN_LOGI_OP :
				case ANTI_JOIN_LOGI_OP :
				case LATERAL_LEFT_JOIN_LOGI_OP :
				case LATERAL_INNER_JOIN_LOGI_OP :
				{
					plan_sub_queries_of_expression(swp->join_expr, swp, sqi, interim_var_counter, error);
					if((*error))
						return ;
					break;
				}
				case LATERAL_MATCHER_LOGI_OP :
				{
					if(swp->lateral_sub_query != NULL)
					{
						plan_sub_query(swp->lateral_sub_query, swp, sqi, interim_var_counter, error);
						if((*error))
							return ;
					}
					break;
				}
				default :
					break;
			}
		}
	}while(get_element_count_arraylist(&(lp_p->sub_queries)) != sub_queries_before_pass); // repeat until a full pass binds nothing new
}

static logical_operator* process_logical_planning_for_relation_input(const relation_input* ri_p, logical_plan* lp_p, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error)
{
	logical_operator* lo_out_p = NULL;

	switch(ri_p->type)
	{
		case RELATION :
		{
			// first find a cte that matches
			logical_plan* found_cte = find_cte_by_cte_name_from_current_plan(lp_p, &(ri_p->relation_name));
			if(found_cte != NULL)
			{
				// a CTE referenced from within its own body is still being planned (its output operator is not
				// set yet) : this is a recursive reference, which is not supported yet. reject before allocating.
				if(found_cte->output_operator == NULL)
				{
					(*error) = LOGICAL_PLAN_CTE_RECURSIVE_REFERENCE;
					return NULL;
				}

				// name the scan by the CTE's own name (like a table scan is named by its table), so that an
				// unaliased reference (FROM c) resolves c.x ; an explicit alias, if present, renames it below
				lo_out_p = get_new_logical_operator(CTE_SCAN_LOGI_OP, get_new_logical_tuple_def(&(ri_p->relation_name), 10), lp_p);

				lo_out_p->cte = found_cte;

				// output_def now can be populated
				{
					logical_operator* lo_cte_out_p = found_cte->output_operator;
					for(cy_uint i = 0; i < get_attrs_count_in_logical_tuple_def(lo_cte_out_p->output_def); i++)
						push_back_new_attr_in_logical_tuple_def(lo_out_p->output_def, &(get_attr_def_by_position_from_logical_tuple_def(lo_cte_out_p->output_def, i)->name));
				}

				break;
			}

			// if not find table from the schema
			logical_tuple_def* table_def = sqi->fetch_table_schema_by_name(&(ri_p->relation_name), sqi->schema_context);
			if(table_def == NULL)
			{
				(*error) = LOGICAL_PLAN_UNIDENTIFIED_TABLE;
				return NULL;
			}

			lo_out_p = get_new_logical_operator(TABLE_SCAN_LOGI_OP, table_def, lp_p);
			break;
		}
		case SUB_QUERY :
		{
			dstring interim_sub_query_name;
			get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&interim_sub_query_name, "sub_qu", interim_var_counter);
			lo_out_p = get_new_logical_operator(SUB_QUERY_SCAN_LOGI_OP, get_new_logical_tuple_def(&interim_sub_query_name, 10), lp_p);
			deinit_dstring(&interim_sub_query_name);

			// lets plan the sub query first
			plan_sub_query(ri_p->sub_query, lo_out_p, sqi, interim_var_counter, error);
			if((*error) != LOGICAL_PLAN_SUCCESS)
				return NULL;

			lo_out_p->sub_query = ri_p->sub_query;

			// output_def now can be populated
			{
				logical_operator* lo_sub_query_out_p = ((logical_plan*)(lo_out_p->sub_query->logical_plan))->output_operator;
				for(cy_uint i = 0; i < get_attrs_count_in_logical_tuple_def(lo_sub_query_out_p->output_def); i++)
					push_back_new_attr_in_logical_tuple_def(lo_out_p->output_def, &(get_attr_def_by_position_from_logical_tuple_def(lo_sub_query_out_p->output_def, i)->name));
			}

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

// identical in spirit to process_logical_planning_for_relation_input, but instead of a plain source scan it
// builds a LATERAL_MATCHER_LOGI_OP that scans the given correlated sub query once per row of input_op.
static logical_operator* process_logical_planning_for_lateral_relation_input(const relation_input* ri_p, logical_operator* input_op, int tag_input_operator, logical_plan* lp_p, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error)
{
	if(ri_p->type != SUB_QUERY)
	{
		(*error) = LOGICAL_PLAN_UNSUPPORTED_QUERY;
		return NULL;
	}

	dstring interim_lateral_matcher_name;
	get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&interim_lateral_matcher_name, "lat_m", interim_var_counter);
	logical_operator* lo_out_p = get_new_logical_operator(LATERAL_MATCHER_LOGI_OP, get_new_logical_tuple_def(&interim_lateral_matcher_name, 10), lp_p);
	deinit_dstring(&interim_lateral_matcher_name);

	lo_out_p->input_operator = input_op;

	// plan the correlated sub query with this matcher as its parent operator
	plan_sub_query(ri_p->sub_query, lo_out_p, sqi, interim_var_counter, error);
	if((*error) != LOGICAL_PLAN_SUCCESS)
		return NULL;

	lo_out_p->lateral_sub_query = ri_p->sub_query;

	// output_def = input attrs ++ lateral sub query's output attrs
	if(!push_back_all_from_logical_tuple_def_dup_name_safe(lo_out_p->output_def, input_op->output_def, tag_input_operator))
	{
		(*error) = LOGICAL_PLAN_DUPLICATE_ATTRIBUTE_NAME;
		return NULL;
	}

	// sub query part : behaves like a derived table's rename -> an explicit alias (with optional column list)
	// qualifies the sub query's columns, otherwise the sub query's own output column names are used as-is
	{
		logical_operator* lo_sub_query_out_p = ((logical_plan*)(ri_p->sub_query->logical_plan))->output_operator;
		cy_uint sub_attr_count = get_attrs_count_in_logical_tuple_def(lo_sub_query_out_p->output_def);

		if(!is_empty_arraylist(&(ri_p->columns_as)) && get_element_count_arraylist(&(ri_p->columns_as)) != sub_attr_count)
		{
			(*error) = LOGICAL_PLAN_UNIDENTIFIED_COLUMN;
			return NULL;
		}

		for(cy_uint i = 0; i < sub_attr_count; i++)
		{
			const dstring* col_name = is_empty_arraylist(&(ri_p->columns_as)) ? &(get_attr_def_by_position_from_logical_tuple_def(lo_sub_query_out_p->output_def, i)->name) : get_from_front_of_arraylist(&(ri_p->columns_as), i);
			if(!is_empty_dstring(&(ri_p->as)))
			{
				dstring specific_attr_name;
				init_empty_dstring(&specific_attr_name, 0);
				if(!snprintf_dstring(&specific_attr_name, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(ri_p->as)), printf_dstring_params(col_name)))
					exit(-1);
				logical_attr_def* pushed = push_back_new_attr_in_logical_tuple_def_dup_name_safe(lo_out_p->output_def, &specific_attr_name);
				deinit_dstring(&specific_attr_name);
				if(pushed == NULL)
				{
					(*error) = LOGICAL_PLAN_DUPLICATE_ATTRIBUTE_NAME;
					return NULL;
				}
			}
			else if(push_back_new_attr_in_logical_tuple_def_dup_name_safe(lo_out_p->output_def, col_name) == NULL)
			{
				(*error) = LOGICAL_PLAN_DUPLICATE_ATTRIBUTE_NAME;
				return NULL;
			}
		}
	}

	return lo_out_p;
}

// lqp_pp is NULL if one does not exist yet, parent_operator is only needed for sub-queries
// returns as output for the last output operator for this partial query plan, and it should exist in the lp_pp if that is returned non-NULL
static logical_operator* process_logical_planning_for_dql(const sql_dql* dql, logical_plan* lp_p, const schema_query_interface* sqi, uint64_t* interim_var_counter, logical_plan_error* error)
{
	(*error) = LOGICAL_PLAN_SUCCESS;

	logical_operator* lo_out_p = NULL;

	switch(dql->type)
	{
		case SET_OPERATION :
		{
			logical_operator* left_input_op = process_logical_planning_for_dql(dql->set_operation.left, lp_p, sqi, interim_var_counter, error);
			if(*error)
				return NULL;

			logical_operator* right_input_op = process_logical_planning_for_dql(dql->set_operation.right, lp_p, sqi, interim_var_counter, error);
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
					get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&interim_set_op_name, "inter", interim_var_counter);
					break;
				}
				case SQL_SET_UNION :
				{
					set_type = UNION_LOGI_OP;
					get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&interim_set_op_name, "union", interim_var_counter);
					break;
				}
				case SQL_SET_EXCEPT :
				{
					set_type = EXCEPT_LOGI_OP;
					get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&interim_set_op_name, "excep", interim_var_counter);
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
				scanned_input = process_logical_planning_for_relation_input(&(dql->select_query.base_input), lp_p, sqi, interim_var_counter, error);
				lo_out_p = scanned_input;
				if(*error)
					return NULL;

				// decipher joins too one by one
				for(cy_uint i = 0; i < get_element_count_arraylist(&(dql->select_query.joins_with)); i++)
				{
					const join_with* jw = get_from_front_of_arraylist(&(dql->select_query.joins_with), i);

					logical_operator* left_input_op = scanned_input;

					if(jw->is_lateral)
					{
						// right and full outer lateral joins are not supported as lateral joins
						if(jw->type == RIGHT_JOIN || jw->type == FULL_JOIN)
						{
							(*error) = LOGICAL_PLAN_UNSUPPORTED_LATERAL_JOIN;
							return NULL;
						}

						// only a sub query can truly correlate to the left input ; a direct relation name cannot,
						// so it degenerates into a simple join of one of the 4 types (the regular path below)
						if(jw->input.type == SUB_QUERY)
						{
							// plan the correlated sub query inside a lateral matcher fed by the left input
							logical_operator* lateral_match = process_logical_planning_for_lateral_relation_input(&(jw->input), left_input_op, (i == 0), lp_p, sqi, interim_var_counter, error);
							if(*error)
								return NULL;

							// bolt a lateral left/inner join over the matcher : it always takes the matcher as its
							// input and outputs exactly the matcher's output (cross join lateral -> inner, no ON)
							dstring interim_lateral_join_op_name;
							get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&interim_lateral_join_op_name, "ljoin", interim_var_counter);
							logical_operator* lateral_join_op = get_new_logical_operator((jw->type == LEFT_JOIN) ? LATERAL_LEFT_JOIN_LOGI_OP : LATERAL_INNER_JOIN_LOGI_OP, get_new_logical_tuple_def(&interim_lateral_join_op_name, 10), lp_p);
							deinit_dstring(&interim_lateral_join_op_name);
							lateral_join_op->input_operator = lateral_match;
							if(!push_back_all_from_logical_tuple_def_dup_name_safe(lateral_join_op->output_def, lateral_match->output_def, 0))
							{
								(*error) = LOGICAL_PLAN_DUPLICATE_ATTRIBUTE_NAME;
								return NULL;
							}

							switch(jw->condition_type)
							{
								case NO_JOIN_CONDITION :
								{
									lateral_join_op->join_expr = NULL;
									break;
								}
								case ON_EXPR_JOIN_CONDITION :
								{
									// the matcher's output already carries both the left input's attrs and the sub
									// query's attrs, so resolve the ON expression against that single input (the same
									// split-insert the regular joins use), then run the usual accessibility check
									lateral_join_op->join_expr = split_insert_expression_for_consumer_operator(jw->on_expr, lateral_join_op->input_operator, sqi, interim_var_counter, error);
									if((*error))
										return NULL;
									if(!has_no_1_level_aggregates_and_has_only_accessible_variables(lateral_join_op->join_expr, lateral_join_op, sqi, error))
										return NULL;
									break;
								}
								case USING_JOIN_CONDITION :
								case NATURAL_JOIN_CONDITION :
								{
									(*error) = LOGICAL_PLAN_UNSUPPORTED_QUERY;
									return NULL;
								}
							}

							scanned_input = lateral_join_op;
							lo_out_p = lateral_join_op;
							continue;
						}
						// else : direct relation name -> fall through to the regular simple join below
					}

					logical_operator* right_input_op = process_logical_planning_for_relation_input(&(jw->input), lp_p, sqi, interim_var_counter, error);
					if(*error)
						return NULL;

					dstring interim_join_op_name;
					get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&interim_join_op_name, "join", interim_var_counter);
					logical_operator* join_op = get_new_logical_operator(logical_op_type_for_join(jw->type), get_new_logical_tuple_def(&interim_join_op_name, 10), lp_p);
					deinit_dstring(&interim_join_op_name);
					join_op->left_input_operator = left_input_op;
					join_op->right_input_operator = right_input_op;
					if(!push_back_all_from_logical_tuple_def_dup_name_safe(join_op->output_def, left_input_op->output_def, (i == 0))) // left needs tagging only on first join
					{
						(*error) = LOGICAL_PLAN_DUPLICATE_ATTRIBUTE_NAME;
						return NULL;
					}
					if(!push_back_all_from_logical_tuple_def_dup_name_safe(join_op->output_def, right_input_op->output_def, 1))
					{
						(*error) = LOGICAL_PLAN_DUPLICATE_ATTRIBUTE_NAME;
						return NULL;
					}

					switch(jw->condition_type)
					{
						case NO_JOIN_CONDITION :
						{
							join_op->join_expr = NULL;
							break;
						}
						case ON_EXPR_JOIN_CONDITION :
						{
							// resolve the ON expression against the join's two inputs in turn, so its variables
							// reference those inputs (e.g. "e.dept_id", "d.id") rather than the join's own output.
							// the final check then validates it : no aggregates, and every variable accessible
							// from one of the join's inputs (or the parent plan)
							sql_expression* on_via_left = split_insert_expression_for_consumer_operator(jw->on_expr, join_op->left_input_operator, sqi, interim_var_counter, error);
							if((*error))
								return NULL;
							join_op->join_expr = split_insert_expression_for_consumer_operator(on_via_left, join_op->right_input_operator, sqi, interim_var_counter, error);
							delete_clone_sql_expr(on_via_left);
							if((*error))
								return NULL;
							if(!has_no_1_level_aggregates_and_has_only_accessible_variables(join_op->join_expr, join_op, sqi, error))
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
				get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&interim_where_op_name, "wher", interim_var_counter);
				logical_operator* where_op = get_new_logical_operator(SELECTION_LOGI_OP, get_new_logical_tuple_def(&interim_where_op_name, 10), lp_p);
				deinit_dstring(&interim_where_op_name);
				where_op->input_operator = scanned_input;

				// a WHERE condition is resolved against the selection's input; it must stay simple :
				// the final check rejects any level-1 aggregate and any variable the input cannot produce
				where_op->selection_expr = split_insert_expression_for_consumer_operator(dql->select_query.where_expr, where_op->input_operator, sqi, interim_var_counter, error);
				if((*error))
					return NULL;
				if(!has_no_1_level_aggregates_and_has_only_accessible_variables(where_op->selection_expr, where_op, sqi, error))
					return NULL;

				scanned_input = where_op;
				lo_out_p = where_op;
			}

			// GROUP BY: a pre-aggregation projection (that materializes each key expression) feeds an
			// aggregation operator that keeps those keys. aggregate values are appended to the aggregation
			// on demand as having / projection / order-by reference them (through split_insert's aggregation
			// case). has_aggregation records whether an aggregation already sits in the pipeline.
			int has_aggregation = 0;
			if(!is_empty_arraylist(&(dql->select_query.group_by)))
			{
				dstring proj_earlier_name;
				get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&proj_earlier_name, "proj", interim_var_counter);
				logical_operator* proj_earlier_op = get_new_logical_operator(PROJECTION_LOGI_OP, get_new_logical_tuple_def(&proj_earlier_name, 10), lp_p);
				deinit_dstring(&proj_earlier_name);
				proj_earlier_op->input_operator = lo_out_p;

				dstring agg_name;
				get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&agg_name, "aggr", interim_var_counter);
				logical_operator* agg_op = get_new_logical_operator(AGGREGATION_LOGI_OP, get_new_logical_tuple_def(&agg_name, 10), lp_p);
				deinit_dstring(&agg_name);
				agg_op->input_operator = proj_earlier_op;

				for(cy_uint i = 0; i < get_element_count_arraylist(&(dql->select_query.group_by)); i++)
				{
					const sql_expression* key_expr = get_from_front_of_arraylist(&(dql->select_query.group_by), i);

					// resolve the key through the pre-aggregation projection's INPUT (like ORDER BY resolves a
					// sort key through its producer), so a computed key, or one carrying a correlated operand,
					// comes back expressed over that input instead of being rejected for not already being a
					// single column
					sql_expression* key_clone = split_insert_expression_for_consumer_operator(key_expr, proj_earlier_op->input_operator, sqi, interim_var_counter, error);
					if(*error)
						return NULL;

					// a group key must carry no level-1 aggregate and only variables the projection's input can
					// produce (locally or by correlation); otherwise it cannot be grouped on
					if(!has_no_1_level_aggregates_and_has_only_accessible_variables(key_clone, proj_earlier_op, sqi, error))
					{
						delete_clone_sql_expr(key_clone);
						return NULL;
					}

					// materialize the key as a column of the pre-aggregation projection (reusing an identical one
					// if present); ownership of key_clone passes to the projection
					sql_expression_hashed_entry* proj_entry = get_new_sql_expression_hashed_entry(key_clone, 1, 1);
					sql_expression_hashed_entry* proj_found = (sql_expression_hashed_entry*) find_equals_in_hashmap(&(proj_earlier_op->projection_exprs), proj_entry);
					logical_attr_def* proj_attr;
					if(proj_found != NULL)
					{
						delete_sql_expression_hashed_entry(proj_entry); // duplicate : frees key_clone too
						proj_attr = proj_found->value;
					}
					else
					{
						insert_in_hashmap(&(proj_earlier_op->projection_exprs), proj_entry);
						dstring minted;
						get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&minted, "attr", interim_var_counter);
						proj_attr = push_back_new_attr_in_logical_tuple_def(proj_earlier_op->output_def, &minted);
						deinit_dstring(&minted);
						proj_entry->value = proj_attr;
						proj_attr->value = proj_entry;
					}

					// mirror it as a key attribute of the aggregation output, and keep the reference
					// "<proj output tuple>.<attr>" in key_exprs - exactly the form split_insert yields when a
					// later clause's key reference is resolved against the aggregation, so key equivalence
					// matches. group keys stay the first keys_count output columns of the aggregation, in
					// group-by order (this ordering convention is kept intact)
					logical_attr_def* key_attr = push_back_new_attr_in_logical_tuple_def(agg_op->output_def, &(proj_attr->name));
					agg_op->agg_info.keys_count++;

					dstring key_ref_name;
					init_empty_dstring(&key_ref_name, 0);
					if(!snprintf_dstring(&key_ref_name, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(proj_earlier_op->output_def->name)), printf_dstring_params(&(proj_attr->name))))
						exit(-1);
					sql_expression* key_ref_expr = new_valued_sql_expr(SQL_VAR, key_ref_name); // consumes key_ref_name

					sql_expression_hashed_entry* key_ref = get_new_sql_expression_hashed_entry(key_ref_expr, 1, 1);
					key_ref->value = key_attr;
					key_attr->value = key_ref;
					insert_in_hashmap(&(agg_op->agg_info.key_exprs), key_ref);
				}

				lo_out_p = agg_op;
				has_aggregation = 1;
			}

			// HAVING: a selection over the aggregation (or over the current input when there is no group by).
			// aggregates are allowed and get appended to the aggregation when resolved against it
			if(dql->select_query.having_expr != NULL)
			{
				// HAVING implies aggregation : if none sits in the pipeline yet (no GROUP BY), insert a
				// pre-aggregation projection and a keyless aggregation first, so the having clause's aggregates
				// have somewhere to be computed and any non-aggregated reference is correctly rejected
				if(!has_aggregation)
				{
					dstring proj_earlier_name;
					get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&proj_earlier_name, "proj", interim_var_counter);
					logical_operator* proj_earlier_op = get_new_logical_operator(PROJECTION_LOGI_OP, get_new_logical_tuple_def(&proj_earlier_name, 10), lp_p);
					deinit_dstring(&proj_earlier_name);
					proj_earlier_op->input_operator = lo_out_p;

					dstring agg_name;
					get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&agg_name, "aggr", interim_var_counter);
					logical_operator* agg_op = get_new_logical_operator(AGGREGATION_LOGI_OP, get_new_logical_tuple_def(&agg_name, 10), lp_p);
					deinit_dstring(&agg_name);
					agg_op->input_operator = proj_earlier_op; // keyless : keys_count stays 0

					lo_out_p = agg_op;
					has_aggregation = 1;
				}

				dstring having_name;
				get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&having_name, "havi", interim_var_counter);
				logical_operator* having_op = get_new_logical_operator(SELECTION_LOGI_OP, get_new_logical_tuple_def(&having_name, 10), lp_p);
				deinit_dstring(&having_name);
				having_op->input_operator = lo_out_p;

				// resolve HAVING against the pipeline top; when an aggregation is present its aggregates get
				// absorbed there, so the final check then requires only accessible variables and no stray aggregate
				having_op->selection_expr = split_insert_expression_for_consumer_operator(dql->select_query.having_expr, lo_out_p, sqi, interim_var_counter, error);
				if((*error))
					return NULL;
				if(!has_no_1_level_aggregates_and_has_only_accessible_variables(having_op->selection_expr, having_op, sqi, error))
					return NULL;

				lo_out_p = having_op;
			}

			// final PROJECTION: one output column per projected expression. a lone "*" is treated as identity
			// (no projection operator is added). the result-column names each projection resolved to are kept
			const arraylist* projections = &(dql->select_query.projections);
			cy_uint np = get_element_count_arraylist(projections);
			logical_operator* proj_op = NULL;
			int any_as = 0;

			int is_pure_star = 0;
			if(np == 1)
			{
				const projection* only = get_from_front_of_arraylist(projections, 0);
				if(only->projection_expr->type == SQL_VAR
					&& compare_dstring(&(only->projection_expr->value), &get_dstring_pointing_to_literal_cstring("*")) == 0
					&& is_empty_dstring(&(only->as)))
					is_pure_star = 1;
			}

			if(!is_pure_star && np > 0)
			{
				dstring proj_name;
				get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&proj_name, "proj", interim_var_counter);
				proj_op = get_new_logical_operator(PROJECTION_LOGI_OP, get_new_logical_tuple_def(&proj_name, 10), lp_p);
				deinit_dstring(&proj_name);
				proj_op->input_operator = lo_out_p;

				// resolve every projection expression against the projection's input
				sql_expression** clones = malloc(sizeof(sql_expression*) * np);
				for(cy_uint i = 0; i < np; i++)
				{
					const projection* pr = get_from_front_of_arraylist(projections, i);
					clones[i] = split_insert_expression_for_consumer_operator(pr->projection_expr, proj_op->input_operator, sqi, interim_var_counter, error);
					if(*error)
					{
						for(cy_uint j = 0; j < i; j++)
							delete_clone_sql_expr(clones[j]);
						free(clones);
						return NULL;
					}
				}

				// if any resolved clone still carries an aggregate and no aggregation is in the pipeline yet,
				// insert a pre-aggregation projection and a keyless aggregation right below this projection,
				// discard the clones and resolve them all again against the aggregation
				if(!has_aggregation)
				{
					int need_aggregation = 0;
					for(cy_uint i = 0; i < np && !need_aggregation; i++)
					{
						need_aggregation = expression_has_1_level_aggregate(clones[i], sqi, error);
						if(*error)
						{
							for(cy_uint j = 0; j < np; j++)
								delete_clone_sql_expr(clones[j]);
							free(clones);
							return NULL;
						}
					}

					if(need_aggregation)
					{
						for(cy_uint i = 0; i < np; i++)
							delete_clone_sql_expr(clones[i]);

						dstring proj_earlier_name;
						get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&proj_earlier_name, "proj", interim_var_counter);
						logical_operator* proj_earlier_op = get_new_logical_operator(PROJECTION_LOGI_OP, get_new_logical_tuple_def(&proj_earlier_name, 10), lp_p);
						deinit_dstring(&proj_earlier_name);
						proj_earlier_op->input_operator = lo_out_p;

						dstring agg_name;
						get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&agg_name, "aggr", interim_var_counter);
						logical_operator* agg_op = get_new_logical_operator(AGGREGATION_LOGI_OP, get_new_logical_tuple_def(&agg_name, 10), lp_p);
						deinit_dstring(&agg_name);
						agg_op->input_operator = proj_earlier_op; // keyless : keys_count stays 0

						proj_op->input_operator = agg_op;
						has_aggregation = 1;

						for(cy_uint i = 0; i < np; i++)
						{
							const projection* pr = get_from_front_of_arraylist(projections, i);
							clones[i] = split_insert_expression_for_consumer_operator(pr->projection_expr, proj_op->input_operator, sqi, interim_var_counter, error);
							if(*error)
							{
								for(cy_uint j = 0; j < i; j++)
									delete_clone_sql_expr(clones[j]);
								free(clones);
								return NULL;
							}
						}
					}
				}

				// each clone must now be executable by this projection (final check); otherwise bail. then
				// insert it as an output column - the projection always produces a column per expression
				for(cy_uint i = 0; i < np; i++)
				{
					const projection* pr = get_from_front_of_arraylist(projections, i);

					if(!has_no_1_level_aggregates_and_has_only_accessible_variables(clones[i], proj_op, sqi, error))
					{
						for(cy_uint j = i; j < np; j++)
							delete_clone_sql_expr(clones[j]);
						free(clones);
						return NULL;
					}

					// name the output column after the projected item : a plain column keeps its own name
					// (so derived tables / outer queries can reference it by that name), anything else gets a
					// fresh interim name. an explicit AS is applied later by the rename operator
					dstring minted;
					logical_attr_def* attr;
					if(pr->projection_expr->type == SQL_VAR)
					{
						const char* vb = get_byte_array_dstring(&(pr->projection_expr->value));
						cy_uint vn = get_char_count_dstring(&(pr->projection_expr->value));
						cy_uint start = 0;
						for(cy_uint k = 0; k < vn; k++)
							if(vb[k] == '.')
								start = k + 1;
						dstring base_name = get_dstring_pointing_to((char*)(vb + start), vn - start);
						attr = push_back_new_attr_in_logical_tuple_def(proj_op->output_def, &base_name);
					}
					else
					{
						get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&minted, "attr", interim_var_counter);
						attr = push_back_new_attr_in_logical_tuple_def(proj_op->output_def, &minted);
						deinit_dstring(&minted);
					}
					sql_expression_hashed_entry* ent = get_new_sql_expression_hashed_entry(clones[i], 1, 1);
					ent->value = attr;
					attr->value = ent;
					insert_in_hashmap(&(proj_op->projection_exprs), ent);

					if(!is_empty_dstring(&(pr->as)))
						any_as = 1;
				}
				free(clones);

				lo_out_p = proj_op;
			}

			// RENAME: the projection list is always present, so when any projection carries an AS we add a
			// dedicated rename operator on top of the projection, in its own block
			if(proj_op != NULL && any_as)
			{
				dstring rename_name;
				get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&rename_name, "renm", interim_var_counter);
				logical_operator* rename_op = get_new_logical_operator(RENAME_LOGI_OP, get_new_logical_tuple_def(&rename_name, np), lp_p);
				deinit_dstring(&rename_name);
				rename_op->input_operator = proj_op;
				for(cy_uint i = 0; i < np; i++)
				{
					const projection* pr = get_from_front_of_arraylist(projections, i);
					logical_attr_def* src_attr = get_attr_def_by_position_from_logical_tuple_def(proj_op->output_def, i);
					push_back_new_attr_in_logical_tuple_def(rename_op->output_def, is_empty_dstring(&(pr->as)) ? &(src_attr->name) : &(pr->as));
				}
				lo_out_p = rename_op;
			}

			// SELECT DISTINCT : dedup the result rows. distinct is a source-boundary operator (it does not let
			// new variables pass through it), so it just mirrors its input's columns and sits on top of them
			if(dql->select_query.projection_mode == SQL_RESULT_SET_DISTINCT)
			{
				dstring dist_name;
				get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&dist_name, "dist", interim_var_counter);
				cy_uint dcols = get_attrs_count_in_logical_tuple_def(lo_out_p->output_def);
				logical_operator* distinct_op = get_new_logical_operator(DISTINCT_LOGI_OP, get_new_logical_tuple_def(&dist_name, dcols), lp_p);
				deinit_dstring(&dist_name);
				distinct_op->input_operator = lo_out_p;
				for(cy_uint i = 0; i < dcols; i++)
					push_back_new_attr_in_logical_tuple_def(distinct_op->output_def, &(get_attr_def_by_position_from_logical_tuple_def(lo_out_p->output_def, i)->name));
				lo_out_p = distinct_op;
			}

			break;
		}
	}

	// ORDER BY / OFFSET / LIMIT belong to the whole dql (both SET operations and SELECT) and sit on top of lo_out_p
	if(lo_out_p != NULL && !is_empty_arraylist(&(dql->ordered_by)))
	{
		dstring sort_name;
		get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&sort_name, "sort", interim_var_counter);
		logical_operator* sort_op = get_new_logical_operator(SORT_LOGI_OP, get_new_logical_tuple_def(&sort_name, 10), lp_p);
		deinit_dstring(&sort_name);
		sort_op->input_operator = lo_out_p;

		// the number of real output columns, before any sort-key materialization appends extra ones
		cy_uint real_output_count = get_attrs_count_in_logical_tuple_def(lo_out_p->output_def);

		// a materializing projection for sort keys, created lazily : set only when a key is not already a plain
		// column (so a projection must sit right above the sort's producer to compute it). once it exists, every
		// key is resolved through proj_op->input_operator and wired into proj_op (reusing an identical column),
		// built exactly like a GROUP BY pre-aggregation projection. it identity-copies every column its input
		// currently exposes (positions preserved) so earlier keys and the real output columns stay addressable
		logical_operator* proj_op = NULL;

		cy_uint nkeys = get_element_count_arraylist(&(dql->ordered_by));
		cy_uint* key_positions = malloc(sizeof(cy_uint) * nkeys); // each key's column position in the sort's input
		int*     key_desc      = malloc(sizeof(int) * nkeys);

		for(cy_uint i = 0; i < nkeys; i++)
		{
			const order_by* ob = get_from_front_of_arraylist(&(dql->ordered_by), i);

			// resolve against proj_op's input if a projection is already in place, else against the producer
			sql_expression* key = split_insert_expression_for_consumer_operator(ob->ordering_expr, (proj_op != NULL) ? proj_op->input_operator : sort_op->input_operator, sqi, interim_var_counter, error);
			if(*error)
			{
				free(key_positions);
				free(key_desc);
				return NULL;
			}

			// the key must be computed before the sort. if it is not a plain column the producer makes, a
			// projection is created right above the producer (as the sort's input) to compute it
			if(proj_op == NULL && key->type != SQL_VAR)
			{
				dstring proj_name;
				get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&proj_name, "proj", interim_var_counter);
				proj_op = get_new_logical_operator(PROJECTION_LOGI_OP, get_new_logical_tuple_def(&proj_name, 10), lp_p);
				deinit_dstring(&proj_name);
				proj_op->input_operator = sort_op->input_operator; // same operator the key was just resolved against
				for(cy_uint k = 0; k < get_attrs_count_in_logical_tuple_def(proj_op->input_operator->output_def); k++)
				{
					const logical_attr_def* src = get_attr_def_by_position_from_logical_tuple_def(proj_op->input_operator->output_def, k);
					dstring vname;
					init_empty_dstring(&vname, 0);
					if(!snprintf_dstring(&vname, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(proj_op->input_operator->output_def->name)), printf_dstring_params(&(src->name))))
						exit(-1);
					sql_expression* v = new_valued_sql_expr(SQL_VAR, vname);
					logical_attr_def* a = push_back_new_attr_in_logical_tuple_def(proj_op->output_def, &(src->name));
					sql_expression_hashed_entry* ent = get_new_sql_expression_hashed_entry(v, 1, 1);
					ent->value = a;
					a->value = ent;
					insert_in_hashmap(&(proj_op->projection_exprs), ent);
				}
				sort_op->input_operator = proj_op;
			}

			logical_attr_def* key_col;
			if(proj_op != NULL)
			{
				// the key must be computable by proj_op (no level-1 aggregate, only variables its input makes)
				if(!has_no_1_level_aggregates_and_has_only_accessible_variables(key, proj_op, sqi, error))
				{
					delete_clone_sql_expr(key);
					if(!(*error))
						(*error) = LOGICAL_PLAN_UNCOMPUTABLE_INTERMEDIATE;
					free(key_positions);
					free(key_desc);
					return NULL;
				}
				// insert the key expression as a column of proj_op, reusing an identical one if present, and
				// carry the (possibly new) column forward. ownership of key passes to the projection
				sql_expression_hashed_entry* key_entry = get_new_sql_expression_hashed_entry(key, 1, 1);
				sql_expression_hashed_entry* found_entry = (sql_expression_hashed_entry*) find_equals_in_hashmap(&(proj_op->projection_exprs), key_entry);
				if(found_entry != NULL)
				{
					delete_sql_expression_hashed_entry(key_entry); // frees key too
					key_col = found_entry->value;
				}
				else
				{
					insert_in_hashmap(&(proj_op->projection_exprs), key_entry);
					dstring minted;
					get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&minted, "attr", interim_var_counter);
					key_col = push_back_new_attr_in_logical_tuple_def(proj_op->output_def, &minted);
					deinit_dstring(&minted);
					key_entry->value = key_col;
					key_col->value = key_entry;
				}
			}
			else
			{
				// no projection needed : the key is a plain column the producer already makes
				key_col = get_attr_def_by_identifier_from_logical_tuple_def(sort_op->input_operator->output_def, &(key->value));
				delete_clone_sql_expr(key);
				if(key_col == NULL)
				{
					(*error) = LOGICAL_PLAN_UNCOMPUTABLE_INTERMEDIATE;
					free(key_positions);
					free(key_desc);
					return NULL;
				}
			}

			key_positions[i] = key_col->position_index;
			key_desc[i] = (ob->dir == ORDER_BY_DESC);
		}

		// the sort preserves its producer's rows : mirror every producer column into the sort's own output
		for(cy_uint i = 0; i < get_attrs_count_in_logical_tuple_def(sort_op->input_operator->output_def); i++)
			push_back_new_attr_in_logical_tuple_def(sort_op->output_def, &(get_attr_def_by_position_from_logical_tuple_def(sort_op->input_operator->output_def, i)->name));

		// mark each key column (by its producer position) with its direction : value NULL ascending, else desc
		for(cy_uint i = 0; i < nkeys; i++)
		{
			logical_attr_def* k = get_attr_def_by_position_from_logical_tuple_def(sort_op->output_def, key_positions[i]);
			if(is_full_arraylist(&(sort_op->sort_key_attrs)) && !expand_arraylist(&(sort_op->sort_key_attrs)))
				exit(-1);
			push_back_to_arraylist(&(sort_op->sort_key_attrs), k);
			k->value = key_desc[i] ? ((void*) k) : NULL;
		}
		free(key_positions);
		free(key_desc);

		lo_out_p = sort_op;

		// a sort key we had to materialize (here or through case 1's push-down) leaves the sort carrying
		// columns the query never asked for; cap it with an identity projection that keeps only the real
		// output columns (all its projection expressions are plain variables), dropping the extras
		if(get_attrs_count_in_logical_tuple_def(sort_op->output_def) > real_output_count)
		{
			dstring skim_name;
			get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&skim_name, "proj", interim_var_counter);
			logical_operator* skim_op = get_new_logical_operator(PROJECTION_LOGI_OP, get_new_logical_tuple_def(&skim_name, 10), lp_p);
			deinit_dstring(&skim_name);
			skim_op->input_operator = sort_op;

			for(cy_uint i = 0; i < real_output_count; i++)
			{
				const logical_attr_def* src = get_attr_def_by_position_from_logical_tuple_def(sort_op->output_def, i);

				dstring vname;
				init_empty_dstring(&vname, 0);
				if(!snprintf_dstring(&vname, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(sort_op->output_def->name)), printf_dstring_params(&(src->name))))
					exit(-1);
				sql_expression* v = new_valued_sql_expr(SQL_VAR, vname);

				logical_attr_def* a = push_back_new_attr_in_logical_tuple_def(skim_op->output_def, &(src->name));
				sql_expression_hashed_entry* ent = get_new_sql_expression_hashed_entry(v, 1, 0);
				ent->value = a;
				a->value = ent;
				insert_in_hashmap(&(skim_op->projection_exprs), ent);
			}

			lo_out_p = skim_op;
		}
	}

	if(lo_out_p != NULL && dql->offset_expr != NULL)
	{
		dstring offset_name;
		get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&offset_name, "offs", interim_var_counter);
		logical_operator* offset_op = get_new_logical_operator(OFFSET_LOGI_OP, get_new_logical_tuple_def(&offset_name, 10), lp_p);
		deinit_dstring(&offset_name);
		offset_op->input_operator = lo_out_p;

		// the offset preserves its producer's rows : mirror every producer column into its own output
		for(cy_uint i = 0; i < get_attrs_count_in_logical_tuple_def(offset_op->input_operator->output_def); i++)
			push_back_new_attr_in_logical_tuple_def(offset_op->output_def, &(get_attr_def_by_position_from_logical_tuple_def(offset_op->input_operator->output_def, i)->name));

		// a count expression carries no columns of this query, so it is resolved against the parent plan
		offset_op->count_expr = split_insert_expression_via_parent_plan(dql->offset_expr, offset_op, sqi, interim_var_counter, error);
		if((*error))
			return NULL;
		if(!has_no_1_level_aggregates_and_has_only_accessible_variables(offset_op->count_expr, offset_op, sqi, error)) // this expression will surely never have variables pointing to this logical plan 
			return NULL;

		lo_out_p = offset_op;
	}

	if(lo_out_p != NULL && dql->limit_expr != NULL)
	{
		dstring limit_name;
		get_unique_interim_variable_or_tuple_name_for_logical_query_plan(&limit_name, "limi", interim_var_counter);
		logical_operator* limit_op = get_new_logical_operator(LIMIT_LOGI_OP, get_new_logical_tuple_def(&limit_name, 10), lp_p);
		deinit_dstring(&limit_name);
		limit_op->input_operator = lo_out_p;

		// the limit preserves its producer's rows : mirror every producer column into its own output
		for(cy_uint i = 0; i < get_attrs_count_in_logical_tuple_def(limit_op->input_operator->output_def); i++)
			push_back_new_attr_in_logical_tuple_def(limit_op->output_def, &(get_attr_def_by_position_from_logical_tuple_def(limit_op->input_operator->output_def, i)->name));

		// a count expression carries no columns of this query, so it is resolved against the parent plan
		limit_op->count_expr = split_insert_expression_via_parent_plan(dql->limit_expr, limit_op, sqi, interim_var_counter, error);
		if((*error))
			return NULL;
		if(!has_no_1_level_aggregates_and_has_only_accessible_variables(limit_op->count_expr, limit_op, sqi, error)) // this expression will surely never have variables pointing to this logical plan 
			return NULL;

		lo_out_p = limit_op;
	}

	return lo_out_p;
}

// create logical plan

static int compare_logical_plan_by_cte_name(const void* lp1_vp, const void* lp2_vp)
{
	const logical_plan* lp1_p = lp1_vp;
	const logical_plan* lp2_p = lp2_vp;
	return compare_dstring(&(lp1_p->cte_ref->cte_name), &(lp2_p->cte_ref->cte_name));
}

static cy_uint hash_logical_plan_by_cte_name(const void* lp_vp)
{
	const logical_plan* lp_p = lp_vp;
	cy_uint hash_value = 0;
	const unsigned char* bytes = (unsigned char*) get_byte_array_dstring(&(lp_p->cte_ref->cte_name));
	for(cy_uint i = 0; i < get_char_count_dstring(&(lp_p->cte_ref->cte_name)); i++)
		hash_value = (3 * hash_value + i + 5) + (((cy_uint)(bytes[i])) * 7);
	return hash_value;
}

static logical_plan* get_new_default_logical_plan()
{
	logical_plan* lp_p = malloc(sizeof(logical_plan));
	lp_p->cte_ref = NULL;
	initialize_hashmap(&(lp_p->cte_queries), ELEMENTS_AS_LINKEDLIST_INSERT_AT_HEAD, 5, &simple_hasher(hash_logical_plan_by_cte_name), &simple_comparator(compare_logical_plan_by_cte_name), offsetof(logical_plan, embed_node_by_cte_name));
	lp_p->cte_stack = NULL;
	lp_p->parent_operator = NULL;
	initialize_arraylist(&(lp_p->operators), 0);
	lp_p->output_operator = NULL;
	initialize_arraylist(&(lp_p->sub_queries), 0);
	initialize_bstnode(&(lp_p->embed_node_by_cte_name));
	return lp_p;
}

logical_plan* get_logical_plan_for_sql(const sql* sql, const schema_query_interface* sqi, logical_plan_error* error)
{
	// passed through out the stack to make logical node names and intermediate attributes
	// there will we 1 instance of it through the call stack
	uint64_t interim_var_counter = 1;

	(*error) = LOGICAL_PLAN_SUCCESS;
	logical_plan* lp_p = NULL;

	switch(sql->type)
	{
		case DQL :
		{
			// create a default logical plan
			lp_p = get_new_default_logical_plan();

			// start with all the cte-s
			lp_p->cte_stack = NULL;
			for(cy_uint i = 0; i < get_element_count_arraylist(&(sql->dql_query->with_ctes)); i++)
			{
				plan_cte((sql_cte*) get_from_front_of_arraylist(&(sql->dql_query->with_ctes), i), lp_p, sqi, &interim_var_counter, error);
				if((*error) != LOGICAL_PLAN_SUCCESS)
					break;
			}
			if((*error) != LOGICAL_PLAN_SUCCESS)
			{
				delete_logical_plan(lp_p);
				lp_p = NULL;
				break;
			}

			// then main query, use cte-s by name to reference output_def from it when needed
			lp_p->output_operator = process_logical_planning_for_dql(sql->dql_query, lp_p, sqi, &interim_var_counter, error);
			if((*error) != LOGICAL_PLAN_SUCCESS)
			{
				delete_logical_plan(lp_p);
				lp_p = NULL;
				break;
			}
			fix_ordering_for_logical_plan(lp_p);
			plan_sub_queries_of_logical_plan(lp_p, sqi, &interim_var_counter, error);
			if((*error) != LOGICAL_PLAN_SUCCESS)
			{
				delete_logical_plan(lp_p);
				lp_p = NULL;
				break;
			}
			((sql_dql*)(sql->dql_query))->logical_plan = lp_p; // bind the main (outermost) query's dql to its plan here, outside process_logical_planning_for_dql
			break;
		}
		default :
		{
			(*error) = LOGICAL_PLAN_UNSUPPORTED_QUERY;
			lp_p = NULL;
			break;
		}
	}

	return lp_p;
}

// ---------------------------------------------------------------------------
// deleting functionality of a logical plan
// ---------------------------------------------------------------------------

static void notify_delete_sql_expression_hashed_entry(void* resource_p, const void* data_p)
{
	delete_sql_expression_hashed_entry((sql_expression_hashed_entry*)(data_p));
}

static void notify_delete_logical_plan(void* resource_p, const void* data_p)
{
	delete_logical_plan((logical_plan*)(data_p));
}

static traversal_status null_sub_query_plan_ref_callback(const sql_expression* expr, void* unused)
{
	if((expr->type == SQL_SUB_QUERY || expr->type == SQL_EXISTS) && expr->sub_query != NULL)
		expr->sub_query->logical_plan = NULL;
	else if(expr->type == SQL_IN && expr->in_sub_query != NULL)
		expr->in_sub_query->logical_plan = NULL;
	else if((expr->type == SQL_GT || expr->type == SQL_GTE || expr->type == SQL_LT || expr->type == SQL_LTE || expr->type == SQL_EQ || expr->type == SQL_NEQ)
			&& expr->cmp_rhs_quantfier != SQL_CMP_NONE && expr->right_sub_query != NULL)
		expr->right_sub_query->logical_plan = NULL;
	return CONTINUE_ITERATION;
}
static void null_sub_query_plan_refs_in_expr(const sql_expression* expr)
{
	iterate_over_sql_expr(expr, null_sub_query_plan_ref_callback, NULL, NULL);
}

static void delete_logical_operator(logical_operator* lo_p)
{
	switch(lo_p->type)
	{
		case SUB_QUERY_SCAN_LOGI_OP :
		{
			if(lo_p->sub_query != NULL)
				lo_p->sub_query->logical_plan = NULL;
			break;
		}
		case SELECTION_LOGI_OP :
		{
			if(lo_p->selection_expr != NULL)
			{
				null_sub_query_plan_refs_in_expr(lo_p->selection_expr);
				delete_clone_sql_expr(lo_p->selection_expr);
			}
			break;
		}
		case PROJECTION_LOGI_OP :
		{
			if(lo_p->output_def != NULL)
			{
				for(cy_uint k = 0; k < get_attrs_count_in_logical_tuple_def(lo_p->output_def); k++)
				{
					sql_expression_hashed_entry* he = (sql_expression_hashed_entry*) get_attr_def_by_position_from_logical_tuple_def(lo_p->output_def, k)->value;
					if(he != NULL)
						null_sub_query_plan_refs_in_expr(he->key_expr);
				}
			}
			remove_all_from_hashmap(&(lo_p->projection_exprs), &(notifier_interface){NULL, notify_delete_sql_expression_hashed_entry});
			deinitialize_hashmap(&(lo_p->projection_exprs));
			break;
		}
		case AGGREGATION_LOGI_OP :
		{
			remove_all_from_hashmap(&(lo_p->agg_info.key_exprs), &(notifier_interface){NULL, notify_delete_sql_expression_hashed_entry});
			remove_all_from_hashmap(&(lo_p->agg_info.aggregate_function_exprs), &(notifier_interface){NULL, notify_delete_sql_expression_hashed_entry});
			deinitialize_hashmap(&(lo_p->agg_info.key_exprs));
			deinitialize_hashmap(&(lo_p->agg_info.aggregate_function_exprs));
			break;
		}
		case SORT_LOGI_OP :
		{
			deinitialize_arraylist(&(lo_p->sort_key_attrs));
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
			{
				null_sub_query_plan_refs_in_expr(lo_p->join_expr);
				delete_clone_sql_expr(lo_p->join_expr);
			}
			break;
		}
		case LATERAL_MATCHER_LOGI_OP :
		{
			if(lo_p->lateral_sub_query != NULL)
				lo_p->lateral_sub_query->logical_plan = NULL;
			break;
		}
		case LATERAL_LEFT_JOIN_LOGI_OP :
		case LATERAL_INNER_JOIN_LOGI_OP :
		{
			if(lo_p->join_expr != NULL)
			{
				null_sub_query_plan_refs_in_expr(lo_p->join_expr);
				delete_clone_sql_expr(lo_p->join_expr);
			}
			break;
		}
		case OFFSET_LOGI_OP :
		case LIMIT_LOGI_OP :
		{
			if(lo_p->count_expr != NULL)
			{
				null_sub_query_plan_refs_in_expr(lo_p->count_expr);
				delete_clone_sql_expr(lo_p->count_expr);
			}
			break;
		}
		default :
			break;
	}

	if(lo_p->output_def != NULL)
		delete_logical_tuple_def(lo_p->output_def);

	free(lo_p);
}

void delete_logical_plan(logical_plan* lp_p)
{
	remove_all_from_hashmap(&(lp_p->cte_queries), &(notifier_interface){NULL, notify_delete_logical_plan});
	deinitialize_hashmap(&(lp_p->cte_queries));

	for(cy_uint i = 0; i < get_element_count_arraylist(&(lp_p->operators)); i++)
		delete_logical_operator((logical_operator*) get_from_front_of_arraylist(&(lp_p->operators), i));
	deinitialize_arraylist(&(lp_p->operators));

	for(cy_uint i = 0; i < get_element_count_arraylist(&(lp_p->sub_queries)); i++)
		delete_logical_plan((logical_plan*) get_from_front_of_arraylist(&(lp_p->sub_queries), i));
	deinitialize_arraylist(&(lp_p->sub_queries));

	free(lp_p);
}

// ---------------------------------------------------------------------------
// debug printing of a logical plan
// ---------------------------------------------------------------------------

static void print_tabs(int tabs)
{
	for(int i = 0; i < tabs; i++)
		printf("\t");
}

// prints a single sql_expression inline (or <none> if NULL)
static void print_sql_expression_inline(const sql_expression* expr)
{
	if(expr == NULL)
	{
		printf("<none>");
		return;
	}
	dstring s;
	init_empty_dstring(&s, 0);
	snprint_sql_expr(&s, expr);
	printf(printf_dstring_format, printf_dstring_params(&s));
	deinit_dstring(&s);
}

static void print_sql_dql_inline(const sql_dql* dql)
{
	if(dql == NULL)
	{
		printf("<none>");
		return;
	}
	dstring s;
	init_empty_dstring(&s, 0);
	snprint_dql(&s, dql);
	printf(printf_dstring_format, printf_dstring_params(&s));
	deinit_dstring(&s);
}

static void print_logical_operator(const logical_operator* lo_p, int tabs)
{
	if(lo_p == NULL)
		return;

	print_tabs(tabs);
	printf("#%"PRIu_cy_uint " %s  ->  " printf_dstring_format, lo_p->plan_index, logical_operator_names[lo_p->type], printf_dstring_params(&(lo_p->output_def->name)));
	if(lo_p->right_input_operator != NULL)
		printf("  [left=#%" PRIu_cy_uint ", right=#%" PRIu_cy_uint "]", lo_p->left_input_operator->plan_index, lo_p->right_input_operator->plan_index);
	else if(lo_p->input_operator != NULL)
		printf("  [input=#%" PRIu_cy_uint "]", lo_p->input_operator->plan_index);
	printf("\n");

	// output columns in position-index order, with the expression that produces each (if any)
	print_tabs(tabs + 1);
	printf("output:\n");
	for(cy_uint i = 0; i < get_attrs_count_in_logical_tuple_def(lo_p->output_def); i++)
	{
		const logical_attr_def* a = get_attr_def_by_position_from_logical_tuple_def(lo_p->output_def, i);
		print_tabs(tabs + 2);
		printf("[%" PRIu_cy_uint "] " printf_dstring_format, i, printf_dstring_params(&(a->name)));

		// PROJECTION and AGGREGATION columns carry the expression that computes them, via attr->value,
		// which points to a sql_expression_hashed_entry whose key_expr is that expression
		if((lo_p->type == PROJECTION_LOGI_OP || lo_p->type == AGGREGATION_LOGI_OP) && a->value != NULL)
		{
			if(lo_p->type == AGGREGATION_LOGI_OP)
				printf(" %s", (i < lo_p->agg_info.keys_count) ? "(group key)" : "(aggregate)");
			printf(" = ");
			print_sql_expression_inline(((const sql_expression_hashed_entry*) a->value)->key_expr);
		}
		printf("\n");
	}

	// operator-specific expression(s) / info
	switch(lo_p->type)
	{
		case SUB_QUERY_SCAN_LOGI_OP :
		{
			print_tabs(tabs + 1);
			printf("sub_query: ");
			print_sql_dql_inline(lo_p->sub_query);
			printf("\n");
			break;
		}
		case CTE_SCAN_LOGI_OP :
		{
			print_tabs(tabs + 1);
			printf("cte: %p \n", lo_p->cte);
			break;
		}
		case SELECTION_LOGI_OP :
		{
			print_tabs(tabs + 1);
			printf("filter: ");
			print_sql_expression_inline(lo_p->selection_expr);
			printf("\n");
			break;
		}
		case INNER_JOIN_LOGI_OP :
		case LEFT_JOIN_LOGI_OP :
		case RIGHT_JOIN_LOGI_OP :
		case FULL_JOIN_LOGI_OP :
		case SEMI_JOIN_LOGI_OP :
		case ANTI_JOIN_LOGI_OP :
		{
			print_tabs(tabs + 1);
			printf("on: ");
			print_sql_expression_inline(lo_p->join_expr);
			printf("\n");
			break;
		}
		case LATERAL_MATCHER_LOGI_OP :
		{
			print_tabs(tabs + 1);
			printf("lateral_sub_query: ");
			print_sql_dql_inline(lo_p->lateral_sub_query);
			printf("\n");
			break;
		}
		case LATERAL_LEFT_JOIN_LOGI_OP :
		case LATERAL_INNER_JOIN_LOGI_OP :
		{
			print_tabs(tabs + 1);
			printf("on: ");
			print_sql_expression_inline(lo_p->join_expr);
			printf("\n");
			break;
		}
		case OFFSET_LOGI_OP :
		case LIMIT_LOGI_OP :
		{
			print_tabs(tabs + 1);
			printf("count: ");
			print_sql_expression_inline(lo_p->count_expr);
			printf("\n");
			break;
		}
		case AGGREGATION_LOGI_OP :
		{
			print_tabs(tabs + 1);
			printf("group keys: %" PRIu_cy_uint " (first %" PRIu_cy_uint " output columns)\n", lo_p->agg_info.keys_count, lo_p->agg_info.keys_count);
			break;
		}
		case SORT_LOGI_OP :
		{
			print_tabs(tabs + 1);
			printf("sort keys:\n");
			for(cy_uint i = 0; i < get_element_count_arraylist(&(lo_p->sort_key_attrs)); i++)
			{
				const logical_attr_def* k = get_from_front_of_arraylist(&(lo_p->sort_key_attrs), i);
				print_tabs(tabs + 2);
				printf("[%" PRIu_cy_uint "] " printf_dstring_format " %s\n", k->position_index, printf_dstring_params(&(k->name)), (k->value != NULL) ? "DESC" : "ASC");
			}
			break;
		}
		case UNION_LOGI_OP :
		case INTERSECT_LOGI_OP :
		case EXCEPT_LOGI_OP :
		{
			print_tabs(tabs + 1);
			printf("all: %s\n", lo_p->set_op_is_all ? "yes" : "no");
			break;
		}
		default :
			break;
	}
}

static void print_logical_plan_recursive(const logical_plan* lp_p, int tabs);

// callback used to print each CTE plan held in the cte_queries hashmap
static void print_cte_logical_plan(const void* data, const void* additional_params)
{
	print_logical_plan_recursive((const logical_plan*) data, *((const int*) additional_params));
}

static void print_logical_plan_recursive(const logical_plan* lp_p, int tabs)
{
	if(lp_p == NULL)
		return;

	print_tabs(tabs);
	if(lp_p->cte_ref != NULL)
		printf("PLAN (CTE " printf_dstring_format ") @ %p\n", printf_dstring_params(&(lp_p->cte_ref->cte_name)), lp_p);
	else
		printf("PLAN %p\n", lp_p);

	if(lp_p->parent_operator != NULL)
	{
		print_tabs(tabs);
		printf("SPAWNED BY %p operator at %"PRIu_cy_uint" of %p\n", lp_p->parent_operator, lp_p->parent_operator->plan_index, lp_p->parent_operator->parent_plan);
	}

	if(get_element_count_hashmap(&(lp_p->cte_queries)) > 0)
	{
		print_tabs(tabs);
		printf("CTE QUERIES\n");
		int cte_tabs = tabs + 1;
		for_each_in_hashmap(&(lp_p->cte_queries), print_cte_logical_plan, &cte_tabs);
	}

	print_tabs(tabs);
	printf("OPERATORS\n");
	for(cy_uint i = 0; i < get_element_count_arraylist(&(lp_p->operators)); i++)
		print_logical_operator((const logical_operator*) get_from_front_of_arraylist(&(lp_p->operators), i), tabs + 1);

	for(cy_uint i = 0; i < get_element_count_arraylist(&(lp_p->sub_queries)); i++)
	{
		print_tabs(tabs);
		printf("SUB-QUERY %" PRIu64 "\n", (uint64_t) i);
		print_logical_plan_recursive((const logical_plan*) get_from_front_of_arraylist(&(lp_p->sub_queries), i), tabs + 1);
	}
}

void print_logical_plan(const logical_plan* lp_p)
{
	print_logical_plan_recursive(lp_p, 0);
}