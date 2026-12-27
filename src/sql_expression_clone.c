#include<sqltoast/sql_expression_clone.h>

#include<cutlery/cutlery_math.h>

#include<stdlib.h>

sql_expression* clone_sql_expr(const sql_expression* expr, void* custom_clone_context, sql_expression* (*custom_clone_sql_expr)(void* custom_clone_context, const sql_expression* expr))
{
	// if NULL, return NULL
	if(expr == NULL)
		return NULL;

	// if custom clone can do it, return that
	if(custom_clone_sql_expr != NULL)
	{
		sql_expression* cloned_expr = custom_clone_sql_expr(custom_clone_context, expr);
		if(cloned_expr != NULL)
			return cloned_expr;
	}

	// fallback to default
	switch(expr->type)
	{
		case SQL_MUL_INV :
		case SQL_NEG :
		case SQL_BITNOT :
		case SQL_LOGNOT :
		{
			return new_unary_sql_expr(expr->type, clone_sql_expr(expr->unary_of, custom_clone_context, custom_clone_sql_expr));
		}

		case SQL_ADD :
		case SQL_SUB :
		case SQL_MUL :
		case SQL_DIV :
		case SQL_MOD :
		{
			sql_expression* left_clone = clone_sql_expr(expr->left, custom_clone_context, custom_clone_sql_expr);
			sql_expression* right_clone = clone_sql_expr(expr->right, custom_clone_context, custom_clone_sql_expr);
			return new_binary_sql_expr(expr->type, left_clone, right_clone);
		}

		case SQL_GT :
		case SQL_GTE :
		case SQL_LT :
		case SQL_LTE :
		case SQL_EQ :
		case SQL_NEQ :
		{
			sql_expression* left_clone = clone_sql_expr(expr->left, custom_clone_context, custom_clone_sql_expr);
			if(expr->cmp_rhs_quantfier == SQL_CMP_NONE)
			{
				sql_expression* right_clone = clone_sql_expr(expr->right, custom_clone_context, custom_clone_sql_expr);
				return new_compare_sql_expr(expr->type, expr->cmp_rhs_quantfier, left_clone, right_clone);
			}
			else
				return new_compare_sql_expr(expr->type, expr->cmp_rhs_quantfier, left_clone, expr->right_sub_query); // right_sub_query is just copied and not clone
		}

		case SQL_BITAND :
		case SQL_BITOR :
		case SQL_BITXOR :
		case SQL_LOGAND :
		case SQL_LOGOR :
		case SQL_LOGXOR :
		case SQL_LSHIFT :
		case SQL_RSHIFT :
		case SQL_CONCAT :
		case SQL_LIKE :
		case SQL_IS :
		{
			sql_expression* left_clone = clone_sql_expr(expr->left, custom_clone_context, custom_clone_sql_expr);
			sql_expression* right_clone = clone_sql_expr(expr->right, custom_clone_context, custom_clone_sql_expr);
			return new_binary_sql_expr(expr->type, left_clone, right_clone);
		}

		case SQL_BTWN :
		{
			sql_expression* btwn_input_clone = clone_sql_expr(expr->btwn_input, custom_clone_context, custom_clone_sql_expr);
			sql_expression* bounds_0_clone = clone_sql_expr(expr->bounds[0], custom_clone_context, custom_clone_sql_expr);
			sql_expression* bounds_1_clone = clone_sql_expr(expr->bounds[1], custom_clone_context, custom_clone_sql_expr);
			return new_between_sql_expr(btwn_input_clone, bounds_0_clone, bounds_1_clone);
		}

		case SQL_ADD_FLAT :
		case SQL_MUL_FLAT :
		case SQL_LOGAND_FLAT :
		case SQL_LOGOR_FLAT :
		case SQL_LOGXOR_FLAT :
		case SQL_CONCAT_FLAT :
		{
			arraylist cloned_expr_list;
			initialize_expr_list(&cloned_expr_list);

			for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->expr_list)); i++)
				insert_in_expr_list(&cloned_expr_list, clone_sql_expr(get_from_front_of_arraylist(&(expr->expr_list), i), custom_clone_context, custom_clone_sql_expr));

			return new_flat_sql_expr(expr->type, cloned_expr_list);
		}

		case SQL_IN :
		{
			sql_expression* in_input_clone = clone_sql_expr(expr->in_input, custom_clone_context, custom_clone_sql_expr);

			if(expr->in_sub_query != NULL)
			{
				arraylist cloned_expr_list;
				initialize_arraylist(&cloned_expr_list, 0);

				return new_in_sql_expr(in_input_clone, expr->in_sub_query, cloned_expr_list);
			}
			else
			{
				arraylist cloned_expr_list;
				initialize_expr_list(&cloned_expr_list);

				for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->in_expr_list)); i++)
					insert_in_expr_list(&cloned_expr_list, clone_sql_expr(get_from_front_of_arraylist(&(expr->in_expr_list), i), custom_clone_context, custom_clone_sql_expr));

				return new_in_sql_expr(in_input_clone, NULL, cloned_expr_list);
			}
		}

		case SQL_STR :
		case SQL_NUM :
		case SQL_VAR :
		{
			dstring cloned_value;
			init_copy_dstring(&cloned_value, &(expr->value));
			return new_valued_sql_expr(expr->type, cloned_value);
		}

		case SQL_TRUE :
		case SQL_FALSE :
		case SQL_UNKNOWN :
		case SQL_NULL :
		{
			return new_const_non_valued_sql_expr(expr->type);
		}

		case SQL_PARAMETER :
		{
			if(expr->parameter_resolution != NULL) // skip the parameter and got ahead with returning the child's clone
				return clone_sql_expr(expr->parameter_resolution, custom_clone_context, custom_clone_sql_expr);
			else
			{
				dstring cloned_parameter_name;
				init_copy_dstring(&cloned_parameter_name, &(expr->parameter_name));
				return new_parameter_sql_expr(cloned_parameter_name);
			}
		}

		case SQL_FUNCTION_CALL :
		{
			dstring cloned_func_name;
			init_copy_dstring(&cloned_func_name, &(expr->func_name));

			arraylist cloned_params;
			initialize_expr_list(&cloned_params);
			for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->param_expr_list)); i++)
				insert_in_expr_list(&cloned_params, clone_sql_expr(get_from_front_of_arraylist(&(expr->param_expr_list), i), custom_clone_context, custom_clone_sql_expr));

			sql_expression* cloned_expr = new_func_sql_expr(cloned_func_name, expr->aggregate_mode, cloned_params);

			cloned_expr->is_aggregate = expr->is_aggregate;

			return cloned_expr;
		}

		case SQL_CAST :
		{
			return new_cast_sql_expr(clone_sql_expr(expr->cast_expr, custom_clone_context, custom_clone_sql_expr), expr->cast_type);
		}

		case SQL_SUB_QUERY :
		case SQL_EXISTS :
		{
			return new_sub_query_sql_expr(expr->type, expr->sub_query);
		}

		case SQL_CASE :
		{
			sql_expression* case_expr_clone = clone_sql_expr(expr->case_expr, custom_clone_context, custom_clone_sql_expr);

			arraylist cloned_when_exprs;
			initialize_expr_list(&cloned_when_exprs);

			arraylist cloned_then_exprs;
			initialize_expr_list(&cloned_then_exprs);

			for(cy_uint i = 0; i < max(get_element_count_arraylist(&(expr->when_exprs)), get_element_count_arraylist(&(expr->then_exprs))); i++)
			{
				if(i < get_element_count_arraylist(&(expr->when_exprs)))
					insert_in_expr_list(&cloned_when_exprs, clone_sql_expr(get_from_front_of_arraylist(&(expr->when_exprs), i), custom_clone_context, custom_clone_sql_expr));

				if(i < get_element_count_arraylist(&(expr->then_exprs)))
					insert_in_expr_list(&cloned_then_exprs, clone_sql_expr(get_from_front_of_arraylist(&(expr->then_exprs), i), custom_clone_context, custom_clone_sql_expr));
			}

			sql_expression* else_expr_clone = clone_sql_expr(expr->else_expr, custom_clone_context, custom_clone_sql_expr);

			return new_case_sql_expr(case_expr_clone, cloned_when_exprs, cloned_then_exprs, else_expr_clone);
		}
	}

	return NULL;
}

void delete_clone_sql_expr(sql_expression* expr)
{
	if(expr == NULL)
		return;

	switch(expr->type)
	{
		case SQL_MUL_INV :
		case SQL_NEG :
		case SQL_BITNOT :
		case SQL_LOGNOT :
		{
			delete_clone_sql_expr(expr->unary_of);
			break;
		}

		case SQL_ADD :
		case SQL_SUB :
		case SQL_MUL :
		case SQL_DIV :
		case SQL_MOD :
		case SQL_BITAND :
		case SQL_BITOR :
		case SQL_BITXOR :
		case SQL_LOGAND :
		case SQL_LOGOR :
		case SQL_LOGXOR :
		case SQL_LSHIFT :
		case SQL_RSHIFT :
		case SQL_CONCAT :
		case SQL_LIKE :
		case SQL_IS :
		{
			delete_clone_sql_expr(expr->left);
			delete_clone_sql_expr(expr->right);
			break;
		}

		case SQL_GT :
		case SQL_GTE :
		case SQL_LT :
		case SQL_LTE :
		case SQL_EQ :
		case SQL_NEQ :
		{
			delete_clone_sql_expr(expr->left);
			if(expr->cmp_rhs_quantfier == SQL_CMP_NONE)
				delete_clone_sql_expr(expr->right);
			/*else // not to be done for a clone
				delete_dql(expr->right_sub_query);*/
			break;
		}

		case SQL_BTWN :
		{
			delete_clone_sql_expr(expr->btwn_input);
			delete_clone_sql_expr(expr->bounds[0]);
			delete_clone_sql_expr(expr->bounds[1]);
			break;
		}

		case SQL_ADD_FLAT :
		case SQL_MUL_FLAT :
		case SQL_LOGAND_FLAT :
		case SQL_LOGOR_FLAT :
		case SQL_LOGXOR_FLAT :
		case SQL_CONCAT_FLAT :
		{
			for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->expr_list)); i++)
				delete_clone_sql_expr((sql_expression*)get_from_front_of_arraylist(&(expr->expr_list), i));
			deinitialize_arraylist(&(expr->expr_list));
			break;
		}

		case SQL_IN :
		{
			/*if(expr->in_sub_query) // not to be done for a clone
				delete_dql(expr->in_sub_query);*/
			for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->in_expr_list)); i++)
				delete_clone_sql_expr((sql_expression*)get_from_front_of_arraylist(&(expr->in_expr_list), i));
			delete_clone_sql_expr(expr->in_input);
			deinitialize_arraylist(&(expr->in_expr_list));
			break;
		}

		case SQL_NUM :
		case SQL_STR :
		case SQL_VAR :
		{
			deinit_dstring(&(expr->value));
			break;
		}

		case SQL_PARAMETER :
		{
			deinit_dstring(&(expr->parameter_name));
			break;
		}

		case SQL_TRUE :
		case SQL_FALSE :
		case SQL_UNKNOWN :
		case SQL_NULL :
		{
			break;
		}

		case SQL_FUNCTION_CALL :
		{
			deinit_dstring(&(expr->func_name));
			for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->param_expr_list)); i++)
				delete_clone_sql_expr((sql_expression*)get_from_front_of_arraylist(&(expr->param_expr_list), i));
			deinitialize_arraylist(&(expr->param_expr_list));
			break;
		}

		case SQL_CAST :
		{
			delete_clone_sql_expr(expr->cast_expr);
			/*delete_sql_type(expr->cast_type);*/ // not to be done for a clone
			break;
		}

		case SQL_SUB_QUERY :
		case SQL_EXISTS :
		{
			/*delete_dql(expr->sub_query);*/ // not to be done for a clone
			break;
		}

		case SQL_CASE :
		{
			if(expr->case_expr)
				delete_clone_sql_expr(expr->case_expr);
			for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->when_exprs)); i++)
			{
				sql_expression* x = (sql_expression*) get_from_front_of_arraylist(&(expr->when_exprs), i);
				delete_clone_sql_expr(x);
			}
			deinitialize_arraylist(&(expr->when_exprs));
			for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->then_exprs)); i++)
			{
				sql_expression* x = (sql_expression*) get_from_front_of_arraylist(&(expr->then_exprs), i);
				delete_clone_sql_expr(x);
			}
			deinitialize_arraylist(&(expr->then_exprs));
			if(expr->else_expr)
				delete_clone_sql_expr(expr->else_expr);
			break;
		}
	}
	free(expr);
}

typedef struct pre_order_namer_context pre_order_namer_context;
struct pre_order_namer_context
{
	cy_uint current_index;
	const arraylist* pre_ordered_exprs;
	const dstring* pre_ordered_names;
};

static sql_expression* pre_order_naming_clone(void* custom_clone_context, const sql_expression* expr)
{
	pre_order_namer_context* ponc = custom_clone_context;

	if(ponc->current_index >= get_element_count_arraylist(ponc->pre_ordered_exprs))
		return NULL;

	if(get_from_front_of_arraylist(ponc->pre_ordered_exprs, ponc->current_index) != expr)
		return NULL;

	dstring renamed_name;
	if(!init_copy_dstring(&renamed_name, &(ponc->pre_ordered_names[ponc->current_index])))
		exit(-1);
	sql_expression* clone_expr = new_valued_sql_expr(SQL_VAR, renamed_name);

	ponc->current_index++;

	return clone_expr;
}

sql_expression* clone_sql_expr_from_pre_ordered_naming_list(const sql_expression* expr, const arraylist* pre_ordered_exprs, const dstring* pre_ordered_names)
{
	pre_order_namer_context ponc = {.current_index = 0, pre_ordered_exprs = pre_ordered_exprs, .pre_ordered_names = pre_ordered_names};
	return clone_sql_expr(expr, &ponc, pre_order_naming_clone);
}

typedef struct pre_order_cloner_context pre_order_cloner_context;
struct pre_order_cloner_context
{
	cy_uint current_index;
	const arraylist* pre_ordered_exprs;
	const arraylist* pre_ordered_clones;
};

static sql_expression* pre_order_clone_placer(void* custom_clone_context, const sql_expression* expr)
{
	pre_order_cloner_context* pocc = custom_clone_context;

	if(pocc->current_index >= get_element_count_arraylist(pocc->pre_ordered_exprs))
		return NULL;

	if(get_from_front_of_arraylist(pocc->pre_ordered_exprs, pocc->current_index) != expr)
		return NULL;

	sql_expression* clone_expr = (sql_expression*) get_from_front_of_arraylist(pocc->pre_ordered_clones, pocc->current_index);

	pocc->current_index++;

	return clone_expr;
}

sql_expression* clone_sql_expr_from_pre_ordered_cloning_list(const sql_expression* expr, const arraylist* pre_ordered_exprs, const arraylist* pre_ordered_clones)
{
	pre_order_cloner_context pocc = {.current_index = 0, pre_ordered_exprs = pre_ordered_exprs, .pre_ordered_clones = pre_ordered_clones};
	return clone_sql_expr(expr, &pocc, pre_order_clone_placer);
}