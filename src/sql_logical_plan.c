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

#include<stdlib.h>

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

static void delete_logical_operator(logical_operator* lo_p);
static void delete_logical_plan(logical_plan* lp_p);

// lqp_pp is NULL if one does not exist yet, parent_operator is only needed for sub-queries
static void get_logical_query_plan_for_dql(const sql_dql* dql, schema_query_interface* sqi, logical_plan_error* error, logical_plan** lp_pp, logical_operator* parent_operator, logical_query_plan* lqp_p)
{
	// if lqp_p is NULL, create it
	if((*lp_pp) == NULL)
	{
		(*lp_pp) = malloc(sizeof(logical_plan));
		init_empty_dstring(&((*lp_pp)->cte_name), 0);
		(*lp_pp)->parent_operator = parent_operator;
		initialize_arraylist(&((*lp_pp)->operators), 0); // expand when you push a new one
		initialize_bstnode(&((*lp_pp)->embed_node_by_cte_name));
	}

	logical_plan* lp_p = (*lp_pp);

	switch(dql->type)
	{
		case SET_OPERATION :
		{
			switch(dql->set_operation.op_type)
			{
				case SQL_SET_INTERSECT :
				{
					break;
				}
				case SQL_SET_UNION :
				{
					break;
				}
				case SQL_SET_EXCEPT :
				{
					break;
				}
			}

			// if has order by clause, create it

			// if has offet clause, create it

			// if has limit clause, create it

			break;
		}
		case VALUES_QUERY :
		{
			(*error) = LOGICAL_PLAN_UNSUPPORTED_QUERY;
			delete_logical_plan((*lp_pp));
			(*lp_pp) = NULL;
			break;
		}
		case SELECT_QUERY :
		{
			// decipher from table

			// decipher joins too one by one, concat their outputs one after other

			// resolve where expression, ensure no aggregate functions, make operator out of it

			// if has group by
				// make projection operator for group by keys, ensure it has no aggregate function calls
				// make aggregation operator with only keys
				// make having operator, if it has one, again a selection operator like where clause, for any aggregate function make sure to add it in the aggregation operator
				// make projection operator for final output
			// else
				// analyze all of above if block operators and the ones in order by clause, to see if they have aggregation function call and decide if aggregation having and last projection are needed or not

			// if has order by clause, create it

			// add rename operator as and when needed

			// if has offet clause, create it

			// if has limit clause, create it

			break;
		}
	}
}

logical_query_plan* get_logical_query_plan_for_sql(const sql* sql, schema_query_interface* sqi, logical_plan_error* error)
{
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

static void notify_delete_clone_sql_expr(void* resource_p, const void* data_p)
{
	delete_clone_sql_expr((sql_expression*)(data_p));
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
	delete_logical_tuple_def(lo_p->output_def);

	switch(lo_p->type)
	{
		case SELECTION_LOGI_OP :
		{
			delete_clone_sql_expr(lo_p->selection_expr);
			break;
		}
		case PROJECTION_LOGI_OP :
		{
			remove_all_from_hashmap(&(lo_p->projection_exprs), &(notifier_interface){NULL, notify_delete_clone_sql_expr});
			deinitialize_hashmap(&(lo_p->projection_exprs));
			break;
		}
		case AGGREGATION_LOGI_OP :
		{
			remove_all_from_hashmap(&(lo_p->agg_info.aggregate_function_exprs), &(notifier_interface){NULL, notify_delete_clone_sql_expr});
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
			delete_clone_sql_expr(lo_p->join_expr);
			break;
		}
		case OFFSET_LOGI_OP :
		case LIMIT_LOGI_OP :
		{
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