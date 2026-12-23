#include<sqltoast/sql_expression_merkle_hash.h>

#include<sqltoast/sql_hash.h>

#include<cutlery/cutlery_math.h>

static uint64_t get_merkle_hash_for_dql(const sql_dql* dql);

uint64_t get_merkle_hash_for_sql_expr(sql_expression* expr)
{
	// an absent child contributes the init value (keeps the computation total and crash free)
	if(expr == NULL)
		return MERKEL_HASH_INIT_VALUE;

	// already computed -> return the cached value immediately, no recomputation
	if(expr->merkle_hash != 0)
		return expr->merkle_hash;

	// start from the init value and mix in this node's type before merging any children
	uint64_t h = MERKEL_HASH_INIT_VALUE;
	h = combine_merkle_hashes_for_sqltoast(h, (uint64_t)(expr->type));

	// merge children in the exact same order as iterate_over_sql_expr / clone_sql_expr
	switch(expr->type)
	{
		case SQL_MUL_INV :
		case SQL_NEG :
		case SQL_BITNOT :
		case SQL_LOGNOT :
		{
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->unary_of));
			break;
		}

		case SQL_ADD :
		case SQL_SUB :
		case SQL_MUL :
		case SQL_DIV :
		case SQL_MOD :
		{
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->left));
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->right));
			break;
		}

		case SQL_GT :
		case SQL_GTE :
		case SQL_LT :
		case SQL_LTE :
		case SQL_EQ :
		case SQL_NEQ :
		{
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->left));
			if(expr->cmp_rhs_quantfier == SQL_CMP_NONE)
				h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->right));
			else
				h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_dql(expr->right_sub_query));
			break;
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
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->left));
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->right));
			break;
		}

		case SQL_BTWN :
		{
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->btwn_input));
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->bounds[0]));
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->bounds[1]));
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
				h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr((sql_expression*)get_from_front_of_arraylist(&(expr->expr_list), i)));
			break;
		}

		case SQL_IN :
		{
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->in_input));
			if(expr->in_sub_query != NULL)
				h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_dql(expr->in_sub_query));
			else
				for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->in_expr_list)); i++)
					h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr((sql_expression*)get_from_front_of_arraylist(&(expr->in_expr_list), i)));
			break;
		}

		case SQL_STR :
		case SQL_NUM :
		case SQL_VAR :
		{
			h = combine_merkle_hashes_for_sqltoast(h, hash_value_bytes_of_dstring_for_sqltoast(&(expr->value)));
			break;
		}

		case SQL_TRUE :
		case SQL_FALSE :
		case SQL_UNKNOWN :
		case SQL_NULL :
		{
			break; // type only
		}

		case SQL_PARAMETER :
		{
			// if resolved, the parameter is transparent : its hash is exactly the resolution's hash (skip the parameter itself)
			if(expr->parameter_resolution != NULL)
			{
				expr->merkle_hash = get_merkle_hash_for_sql_expr((sql_expression*)(expr->parameter_resolution));
				return expr->merkle_hash;
			}
			else
				h = combine_merkle_hashes_for_sqltoast(h, hash_value_bytes_of_dstring_for_sqltoast(&(expr->parameter_name)));
			break;
		}

		case SQL_FUNCTION_CALL :
		{
			for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->param_expr_list)); i++)
				h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr((sql_expression*)get_from_front_of_arraylist(&(expr->param_expr_list), i)));
			break;
		}

		case SQL_CAST :
		{
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->cast_expr));
			if(expr->cast_type != NULL)
			{
				dstring cast_type_str;
				init_empty_dstring(&cast_type_str, 0);
				snprint_sql_type(&cast_type_str, expr->cast_type);
				h = combine_merkle_hashes_for_sqltoast(h, hash_value_bytes_of_dstring_for_sqltoast(&cast_type_str));
				deinit_dstring(&cast_type_str);
			}
			break;
		}

		case SQL_SUB_QUERY :
		case SQL_EXISTS :
		{
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_dql(expr->sub_query));
			break;
		}

		case SQL_CASE :
		{
			if(expr->case_expr != NULL)
				h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->case_expr));

			for(cy_uint i = 0; i < max(get_element_count_arraylist(&(expr->when_exprs)), get_element_count_arraylist(&(expr->then_exprs))); i++)
			{
				if(i < get_element_count_arraylist(&(expr->when_exprs)))
					h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr((sql_expression*)get_from_front_of_arraylist(&(expr->when_exprs), i)));
				if(i < get_element_count_arraylist(&(expr->then_exprs)))
					h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr((sql_expression*)get_from_front_of_arraylist(&(expr->then_exprs), i)));
			}

			if(expr->else_expr != NULL)
				h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(expr->else_expr));
			break;
		}
	}

	// a node's own hash is set (and the 0 reserved value avoided) only at the very end
	if(h == 0)
		h = MERKEL_HASH_INIT_VALUE;
	expr->merkle_hash = h;
	return h;
}

void reset_merkle_hashes(sql_expression* expr)
{
	if(expr == NULL)
		return;

	expr->merkle_hash = 0;

	switch(expr->type)
	{
		case SQL_MUL_INV :
		case SQL_NEG :
		case SQL_BITNOT :
		case SQL_LOGNOT :
		{
			reset_merkle_hashes(expr->unary_of);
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
			reset_merkle_hashes(expr->left);
			reset_merkle_hashes(expr->right);
			break;
		}

		case SQL_GT :
		case SQL_GTE :
		case SQL_LT :
		case SQL_LTE :
		case SQL_EQ :
		case SQL_NEQ :
		{
			reset_merkle_hashes(expr->left);
			if(expr->cmp_rhs_quantfier == SQL_CMP_NONE) // right is a sub_query (not an expression) when quantified
				reset_merkle_hashes(expr->right);
			break;
		}

		case SQL_BTWN :
		{
			reset_merkle_hashes(expr->btwn_input);
			reset_merkle_hashes(expr->bounds[0]);
			reset_merkle_hashes(expr->bounds[1]);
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
				reset_merkle_hashes((sql_expression*)get_from_front_of_arraylist(&(expr->expr_list), i));
			break;
		}

		case SQL_IN :
		{
			reset_merkle_hashes(expr->in_input);
			for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->in_expr_list)); i++)
				reset_merkle_hashes((sql_expression*)get_from_front_of_arraylist(&(expr->in_expr_list), i));
			break;
		}

		case SQL_STR :
		case SQL_NUM :
		case SQL_VAR :
		case SQL_TRUE :
		case SQL_FALSE :
		case SQL_UNKNOWN :
		case SQL_NULL :
		case SQL_SUB_QUERY :
		case SQL_EXISTS :
		{
			break; // leaf (no child expressions)
		}

		case SQL_PARAMETER :
		{
			if(expr->parameter_resolution != NULL)
				reset_merkle_hashes((sql_expression*)(expr->parameter_resolution));
			break;
		}

		case SQL_FUNCTION_CALL :
		{
			for(cy_uint i = 0; i < get_element_count_arraylist(&(expr->param_expr_list)); i++)
				reset_merkle_hashes((sql_expression*)get_from_front_of_arraylist(&(expr->param_expr_list), i));
			break;
		}

		case SQL_CAST :
		{
			reset_merkle_hashes(expr->cast_expr);
			break;
		}

		case SQL_CASE :
		{
			if(expr->case_expr != NULL)
				reset_merkle_hashes(expr->case_expr);
			for(cy_uint i = 0; i < max(get_element_count_arraylist(&(expr->when_exprs)), get_element_count_arraylist(&(expr->then_exprs))); i++)
			{
				if(i < get_element_count_arraylist(&(expr->when_exprs)))
					reset_merkle_hashes((sql_expression*)get_from_front_of_arraylist(&(expr->when_exprs), i));
				if(i < get_element_count_arraylist(&(expr->then_exprs)))
					reset_merkle_hashes((sql_expression*)get_from_front_of_arraylist(&(expr->then_exprs), i));
			}
			if(expr->else_expr != NULL)
				reset_merkle_hashes(expr->else_expr);
			break;
		}
	}
}

// ---- internal only : whole dql merkle hash (dqls do not cache this) ----
// a dql contributes ONLY the merkle hashes of the expressions it contains, nothing else :
// no node/relation/join/set-op/order-by enums, no table names, no directions

// folds only the expressions reachable from a relation input into the running hash
static uint64_t combine_relation_input_merkle_hash(uint64_t h, const relation_input* ri)
{
	switch(ri->type)
	{
		case RELATION :      break; // just a table name, contains no expression
		case SUB_QUERY :     h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_dql(ri->sub_query));          break;
		case FUNCTION_CALL : h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(ri->function_call)); break;
	}
	return h;
}

static uint64_t get_merkle_hash_for_dql(const sql_dql* dql)
{
	if(dql == NULL)
		return MERKEL_HASH_INIT_VALUE;

	uint64_t h = MERKEL_HASH_INIT_VALUE;
	// NOTE: with_ctes are intentionally not walked here (CTEs are handled elsewhere in the planner)

	switch(dql->type)
	{
		case SELECT_QUERY :
		{
			const sql_select* sel = &(dql->select_query);

			if(sel->has_base_input)
				h = combine_relation_input_merkle_hash(h, &(sel->base_input));

			for(cy_uint i = 0; i < get_element_count_arraylist(&(sel->joins_with)); i++)
			{
				const join_with* jw = get_from_front_of_arraylist(&(sel->joins_with), i);
				h = combine_relation_input_merkle_hash(h, &(jw->input));
				if(jw->condition_type == ON_EXPR_JOIN_CONDITION)
					h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(jw->on_expr));
			}

			if(sel->where_expr != NULL)
				h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(sel->where_expr));

			for(cy_uint i = 0; i < get_element_count_arraylist(&(sel->group_by)); i++)
				h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr((sql_expression*)get_from_front_of_arraylist(&(sel->group_by), i)));

			if(sel->having_expr != NULL)
				h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(sel->having_expr));

			for(cy_uint i = 0; i < get_element_count_arraylist(&(sel->projections)); i++)
				h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(((const projection*) get_from_front_of_arraylist(&(sel->projections), i))->projection_expr));
			break;
		}

		case SET_OPERATION :
		{
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_dql(dql->set_operation.left));
			h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_dql(dql->set_operation.right));
			break;
		}

		case VALUES_QUERY :
		{
			for(cy_uint r = 0; r < get_element_count_arraylist(&(dql->values_query.values)); r++)
			{
				const arraylist* row = get_from_front_of_arraylist(&(dql->values_query.values), r);
				for(cy_uint c = 0; c < get_element_count_arraylist(row); c++)
					h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr((sql_expression*)get_from_front_of_arraylist(row, c)));
			}
			break;
		}
	}

	// dql level order-by / offset / limit expressions, common to all kinds
	for(cy_uint i = 0; i < get_element_count_arraylist(&(dql->ordered_by)); i++)
		h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(((const order_by*) get_from_front_of_arraylist(&(dql->ordered_by), i))->ordering_expr));
	if(dql->offset_expr != NULL)
		h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(dql->offset_expr));
	if(dql->limit_expr != NULL)
		h = combine_merkle_hashes_for_sqltoast(h, get_merkle_hash_for_sql_expr(dql->limit_expr));

	return h;
}