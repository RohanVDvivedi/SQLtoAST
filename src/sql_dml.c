#include<sqltoast/sql_dml.h>

#include<sqltoast/arraylist_deleter.h>

#include<stdlib.h>
#include<stdio.h>

columns_to_be_set* new_columns_to_be_set(cy_uint capacity)
{
	columns_to_be_set* c = malloc(sizeof(columns_to_be_set));
	initialize_arraylist(&(c->column_names), capacity);
	initialize_arraylist(&(c->value_exprs), capacity);
	return c;
};

sql_dml* new_dml(sql_dml_type type)
{
	sql_dml* dml = malloc(sizeof(sql_dml));
	dml->logical_plan = NULL;
	dml->physical_plan = NULL;

	dml->with_recursive_ctes = 0;
	initialize_arraylist(&(dml->with_ctes), 0);

	dml->type = type;

	switch(dml->type)
	{
		case INSERT_QUERY :
		{
			init_empty_dstring(&(dml->insert_query.table_name), 0);

			initialize_arraylist(&(dml->insert_query.column_name_list), 0);

			dml->insert_query.input_data_query = NULL;

			break;
		}
		case UPDATE_QUERY :
		{
			init_empty_dstring(&(dml->update_query.table_name), 0);

			initialize_arraylist(&(dml->update_query.values_to_be_set), 0);

			dml->update_query.where_expr = NULL;

			break;
		}
		case DELETE_QUERY :
		{
			init_empty_dstring(&(dml->delete_query.table_name), 0);

			dml->delete_query.where_expr = NULL;

			break;
		}
	}

	initialize_arraylist(&(dml->returning_projections), 0);

	return dml;
}

#define snprintf_dstring_safe(...) do{if(!snprintf_dstring(__VA_ARGS__))exit(-1);}while(0)
#define concatenate_dstring_safe(...) do{if(!concatenate_dstring(__VA_ARGS__))exit(-1);}while(0)

void snprint_dml(dstring* str_p, const sql_dml* dml)
{
	if(get_element_count_arraylist(&(dml->with_ctes)) > 0)
	{
		snprintf_dstring_safe(str_p, "WITH ");
		if(dml->with_recursive_ctes)
			snprintf_dstring_safe(str_p, "RECURSIVE ");
		for(cy_uint i = 0; i < get_element_count_arraylist(&(dml->with_ctes)); i++)
		{
			if(i != 0)
				snprintf_dstring_safe(str_p, ", ");

			const sql_cte* cte = get_from_front_of_arraylist(&(dml->with_ctes), i);
			snprint_cte(str_p, cte);
		}
		snprintf_dstring_safe(str_p, " (");
	}

	switch(dml->type)
	{
		case INSERT_QUERY :
		{
			snprintf_dstring_safe(str_p, "INSERT INTO ");
			concatenate_dstring_safe(str_p, &(dml->insert_query.table_name));

			if(get_element_count_arraylist(&(dml->insert_query.column_name_list)) > 0)
			{
				snprintf_dstring_safe(str_p, "(");
				for(cy_uint i = 0; i < get_element_count_arraylist(&(dml->insert_query.column_name_list)); i++)
				{
					if(i != 0)
						snprintf_dstring_safe(str_p, ",");
					concatenate_dstring_safe(str_p, (dstring*) get_from_front_of_arraylist(&(dml->insert_query.column_name_list), i));
				}
				snprintf_dstring_safe(str_p, ")");
			}

			if(dml->insert_query.input_data_query)
			{
				snprintf_dstring_safe(str_p, " ");
				snprint_dql(str_p, dml->insert_query.input_data_query);
			}
			else
			{
				snprintf_dstring_safe(str_p, " DEFAULT VALUES");
			}

			break;
		}
		case UPDATE_QUERY :
		{
			snprintf_dstring_safe(str_p, "UPDATE ");
			concatenate_dstring_safe(str_p, &(dml->update_query.table_name));

			{
				snprintf_dstring_safe(str_p, " SET ");
				for(cy_uint i = 0; i < get_element_count_arraylist(&(dml->update_query.values_to_be_set)); i++)
				{
					if(i != 0)
						snprintf_dstring_safe(str_p, ", ");

					columns_to_be_set* c = (columns_to_be_set*) get_from_front_of_arraylist(&(dml->update_query.values_to_be_set), i);

					snprintf_dstring_safe(str_p, "(");
					for(cy_uint j = 0; j < get_element_count_arraylist(&(c->column_names)); j++)
					{
						if(j != 0)
							snprintf_dstring_safe(str_p, ",");
						concatenate_dstring_safe(str_p, (const dstring*) get_from_front_of_arraylist(&(c->column_names), j));
					}
					snprintf_dstring_safe(str_p, ") = (");
					for(cy_uint j = 0; j < get_element_count_arraylist(&(c->value_exprs)); j++)
					{
						if(j != 0)
							snprintf_dstring_safe(str_p, ",");
						const sql_expression* value_expr = get_from_front_of_arraylist(&(c->value_exprs), j);
						if(value_expr)
						{
							snprintf_dstring_safe(str_p, "(");
							snprint_sql_expr(str_p, value_expr);
							snprintf_dstring_safe(str_p, ")");
						}
						else
							snprintf_dstring_safe(str_p, "DEFAULT");
					}
					snprintf_dstring_safe(str_p, ")");
				}
			}

			if(dml->update_query.where_expr)
			{
				snprintf_dstring_safe(str_p, " WHERE (");
				snprint_sql_expr(str_p, dml->update_query.where_expr);
				snprintf_dstring_safe(str_p, ")");
			}

			break;
		}
		case DELETE_QUERY :
		{
			snprintf_dstring_safe(str_p, "DELETE FROM ");
			concatenate_dstring_safe(str_p, &(dml->delete_query.table_name));

			if(dml->delete_query.where_expr)
			{
				snprintf_dstring_safe(str_p, " WHERE (");
				snprint_sql_expr(str_p, dml->delete_query.where_expr);
				snprintf_dstring_safe(str_p, ")");
			}

			break;
		}
	}

	if(get_element_count_arraylist(&(dml->returning_projections)) > 0)
	{
		snprintf_dstring_safe(str_p, " RETURNING ");
		for(cy_uint i = 0; i < get_element_count_arraylist(&(dml->returning_projections)); i++)
		{
			if(i != 0)
				snprintf_dstring_safe(str_p, ",");
			const projection* p = get_from_front_of_arraylist(&(dml->returning_projections), i);
			snprintf_dstring_safe(str_p, "(");
			snprint_sql_expr(str_p, p->projection_expr);
			snprintf_dstring_safe(str_p, ")");
			if(!is_empty_dstring(&(p->as)))
			{
				snprintf_dstring_safe(str_p, " AS ");
				concatenate_dstring_safe(str_p, &(p->as));
			}
		}
	}

	if(get_element_count_arraylist(&(dml->with_ctes)) > 0)
	{
		snprintf_dstring_safe(str_p, ")");
	}
}

int are_equal_dml(const sql_dml* dml1, const sql_dml* dml2)
{
	if(dml1 == dml2)
		return 1;
	if(dml1 == NULL || dml2 == NULL) // both NULL, is fine handled above
		return 0;

	{
		if(get_element_count_arraylist(&(dml1->with_ctes)) != get_element_count_arraylist(&(dml2->with_ctes)))
			return 0;
		if(get_element_count_arraylist(&(dml1->with_ctes)) > 0 && dml1->with_recursive_ctes != dml2->with_recursive_ctes)
			return 0;
		for(cy_uint i = 0; i < get_element_count_arraylist(&(dml1->with_ctes)); i++)
			if(!are_equal_cte(get_from_front_of_arraylist(&(dml1->with_ctes), i), get_from_front_of_arraylist(&(dml2->with_ctes), i)))
				return 0;
	}

	if(dml1->type != dml2->type)
		return 0;
	switch(dml1->type)
	{
		case INSERT_QUERY :
		{
			if(0 != compare_dstring(&(dml1->insert_query.table_name), &(dml2->insert_query.table_name)))
				return 0;

			if(get_element_count_arraylist(&(dml1->insert_query.column_name_list)) != get_element_count_arraylist(&(dml2->insert_query.column_name_list)))
				return 0;
			for(cy_uint i = 0; i < get_element_count_arraylist(&(dml1->insert_query.column_name_list)); i++)
				if(0 != compare_dstring(get_from_front_of_arraylist(&(dml1->insert_query.column_name_list), i), get_from_front_of_arraylist(&(dml2->insert_query.column_name_list), i)))
					return 0;

			if(!are_equal_dql(dml1->insert_query.input_data_query, dml2->insert_query.input_data_query))
				return 0;

			break;
		}
		case UPDATE_QUERY :
		{
			if(0 != compare_dstring(&(dml1->update_query.table_name), &(dml2->update_query.table_name)))
				return 0;

			{
				if(get_element_count_arraylist(&(dml1->update_query.values_to_be_set)) != get_element_count_arraylist(&(dml2->update_query.values_to_be_set)))
					return 0;
				for(cy_uint i = 0; i < get_element_count_arraylist(&(dml1->update_query.values_to_be_set)); i++)
				{
					const columns_to_be_set* c1 = get_from_front_of_arraylist(&(dml1->update_query.values_to_be_set), i);
					const columns_to_be_set* c2 = get_from_front_of_arraylist(&(dml2->update_query.values_to_be_set), i);

					if(get_element_count_arraylist(&(c1->column_names)) != get_element_count_arraylist(&(c2->column_names)))
						return 0;
					for(cy_uint j = 0; j < get_element_count_arraylist(&(c1->column_names)); j++)
						if(0 != compare_dstring(get_from_front_of_arraylist(&(c1->column_names), j), get_from_front_of_arraylist(&(c2->column_names), j)))
							return 0;

					if(get_element_count_arraylist(&(c1->value_exprs)) != get_element_count_arraylist(&(c2->value_exprs)))
						return 0;
					for(cy_uint j = 0; j < get_element_count_arraylist(&(c1->value_exprs)); j++)
						if(!are_equal_sql_expr(get_from_front_of_arraylist(&(c1->value_exprs), j), get_from_front_of_arraylist(&(c2->value_exprs), j)))
							return 0;
				}
			}

			if(!are_equal_sql_expr(dml1->update_query.where_expr, dml2->update_query.where_expr))
				return 0;

			break;
		}
		case DELETE_QUERY :
		{
			if(0 != compare_dstring(&(dml1->delete_query.table_name), &(dml2->delete_query.table_name)))
				return 0;

			if(!are_equal_sql_expr(dml1->delete_query.where_expr, dml2->delete_query.where_expr))
				return 0;

			break;
		}
	}

	{
		if(get_element_count_arraylist(&(dml1->returning_projections)) != get_element_count_arraylist(&(dml2->returning_projections)))
			return 0;
		for(cy_uint i = 0; i < get_element_count_arraylist(&(dml1->returning_projections)); i++)
		{
			const projection* p1 = get_from_front_of_arraylist(&(dml1->returning_projections), i);
			const projection* p2 = get_from_front_of_arraylist(&(dml2->returning_projections), i);
			if(!are_equal_sql_expr(p1->projection_expr, p2->projection_expr))
				return 0;
			if(0 != compare_dstring(&(p1->as), &(p2->as)))
				return 0;
		}
	}

	return 1;
}

void flatten_exprs_dml(sql_dml* dml)
{
	switch(dml->type)
	{
		case INSERT_QUERY :
		{
			if(dml->insert_query.input_data_query)
				flatten_exprs_dql(dml->insert_query.input_data_query);

			break;
		}
		case UPDATE_QUERY :
		{
			for(cy_uint i = 0; i < get_element_count_arraylist(&(dml->update_query.values_to_be_set)); i++)
			{
				columns_to_be_set* c = (columns_to_be_set*) get_from_front_of_arraylist(&(dml->update_query.values_to_be_set), i);
				for(cy_uint j = 0; j < get_element_count_arraylist(&(c->value_exprs)); j++)
				{
					sql_expression* value_expr = (sql_expression*) get_from_front_of_arraylist(&(c->value_exprs), j);
					if(value_expr)
					{
						value_expr = flatten_similar_associative_operators_in_sql_expression(value_expr);
						set_from_front_in_arraylist(&(c->value_exprs), value_expr, j);
					}
				}
			}

			if(dml->update_query.where_expr)
				dml->update_query.where_expr = flatten_similar_associative_operators_in_sql_expression(dml->update_query.where_expr);

			break;
		}
		case DELETE_QUERY :
		{
			if(dml->delete_query.where_expr)
				dml->delete_query.where_expr = flatten_similar_associative_operators_in_sql_expression(dml->delete_query.where_expr);

			break;
		}
	}
}

void delete_columns_to_be_set(columns_to_be_set* c)
{
	for(cy_uint j = 0; j < get_element_count_arraylist(&(c->column_names)); j++)
	{
		dstring* column_name = (dstring*) get_from_front_of_arraylist(&(c->column_names), j);
		deinit_dstring(column_name);
		free(column_name);
	}
	deinitialize_arraylist(&(c->column_names));
	for(cy_uint j = 0; j < get_element_count_arraylist(&(c->value_exprs)); j++)
	{
		sql_expression* value_expr = (sql_expression*) get_from_front_of_arraylist(&(c->value_exprs), j);
		if(value_expr)
			delete_sql_expr(value_expr);
	}
	deinitialize_arraylist(&(c->value_exprs));
	free(c);
}

void delete_dstring(dstring* d)
{
	deinit_dstring(d);
	free(d);
}

void delete_projection(projection* p);

void delete_dml(sql_dml* dml)
{
	if(dml == NULL)
		return;

	delete_all_and_deinitialize_arraylist_1d(&(dml->with_ctes), (void(*)(void*))delete_cte);

	switch(dml->type)
	{
		case INSERT_QUERY :
		{
			deinit_dstring(&(dml->insert_query.table_name));

			delete_all_and_deinitialize_arraylist_1d(&(dml->insert_query.column_name_list), (void(*)(void*))delete_dstring);

			if(dml->insert_query.input_data_query)
				delete_dql(dml->insert_query.input_data_query);

			break;
		}
		case UPDATE_QUERY :
		{
			deinit_dstring(&(dml->update_query.table_name));

			delete_all_and_deinitialize_arraylist_1d(&(dml->update_query.values_to_be_set), (void(*)(void*))delete_columns_to_be_set);

			if(dml->update_query.where_expr)
				delete_sql_expr(dml->update_query.where_expr);

			break;
		}
		case DELETE_QUERY :
		{
			deinit_dstring(&(dml->delete_query.table_name));

			if(dml->delete_query.where_expr)
				delete_sql_expr(dml->delete_query.where_expr);

			break;
		}
	}

	delete_all_and_deinitialize_arraylist_1d(&(dml->returning_projections), (void(*)(void*))delete_projection);

	free(dml);
}
