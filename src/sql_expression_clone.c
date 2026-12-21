#include<sqltoast/sql_expression_clone.h>

sql_expression* clone_sql_expr(sql_expression* expr, void* custom_clone_context, sql_expression* (*custom_clone_sql_expr)(void* custom_clone_context, sql_expression* expr))
{
}

sql_expression* delete_clone_sql_expr(sql_expression* expr)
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
			delete_sql_expr(expr->unary_of);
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
			delete_sql_expr(expr->left);
			delete_sql_expr(expr->right);
			break;
		}

		case SQL_GT :
		case SQL_GTE :
		case SQL_LT :
		case SQL_LTE :
		case SQL_EQ :
		case SQL_NEQ :
		{
			delete_sql_expr(expr->left);
			if(expr->cmp_rhs_quantfier == SQL_CMP_NONE)
				delete_sql_expr(expr->right);
			/*else // not to be done for a clone
				delete_dql(expr->right_sub_query);*/
			break;
		}

		case SQL_BTWN :
		{
			delete_sql_expr(expr->btwn_input);
			delete_sql_expr(expr->bounds[0]);
			delete_sql_expr(expr->bounds[1]);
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
				delete_sql_expr((sql_expression*)get_from_front_of_arraylist(&(expr->expr_list), i));
			deinitialize_arraylist(&(expr->expr_list));
			break;
		}

		case SQL_IN :
		{
			/*if(expr->in_sub_query) // not to be done for a clone
				delete_dql(expr->in_sub_query);*/
			for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->in_expr_list)); i++)
				delete_sql_expr((sql_expression*)get_from_front_of_arraylist(&(expr->in_expr_list), i));
			delete_sql_expr(expr->in_input);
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
				delete_sql_expr((sql_expression*)get_from_front_of_arraylist(&(expr->param_expr_list), i));
			deinitialize_arraylist(&(expr->param_expr_list));
			break;
		}

		case SQL_CAST :
		{
			delete_sql_expr(expr->cast_expr);
			delete_sql_type(expr->cast_type);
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
				delete_sql_expr(expr->case_expr);
			for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->when_exprs)); i++)
			{
				sql_expression* x = (sql_expression*) get_from_front_of_arraylist(&(expr->when_exprs), i);
				delete_sql_expr(x);
			}
			deinitialize_arraylist(&(expr->when_exprs));
			for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->then_exprs)); i++)
			{
				sql_expression* x = (sql_expression*) get_from_front_of_arraylist(&(expr->then_exprs), i);
				delete_sql_expr(x);
			}
			deinitialize_arraylist(&(expr->then_exprs));
			if(expr->else_expr)
				delete_sql_expr(expr->else_expr);
			break;
		}
	}
	free(expr);
}