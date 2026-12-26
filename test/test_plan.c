#include<stdio.h>
#include<stdlib.h>

#include<cutlery/stream.h>
#include<cutlery/stream_for_file_descriptor.h>
#include<cutlery/stream_for_dstring.h>

#include<sqltoast/sqltoast.h>
#include<sqltoast/sql_logical_plan.h>

logical_tuple_def* fetch_table_schema_by_name(const dstring* table_name, void* schema_context)
{
	if(0 == compare_dstring(table_name, &get_dstring_pointing_to_literal_cstring("a")))
	{
		logical_tuple_def* ltd_p = get_new_logical_tuple_def(table_name, 10);
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("id"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("x"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("y"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("z"));
		return ltd_p;
	}
	else if(0 == compare_dstring(table_name, &get_dstring_pointing_to_literal_cstring("b")))
	{
		logical_tuple_def* ltd_p = get_new_logical_tuple_def(table_name, 10);
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("id"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("p"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("q"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("r"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("s"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("a_id"));
		return ltd_p;
	}
	else if(0 == compare_dstring(table_name, &get_dstring_pointing_to_literal_cstring("emp")))
	{
		logical_tuple_def* ltd_p = get_new_logical_tuple_def(table_name, 10);
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("id"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("name"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("age"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("dep_id"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("salary"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("yoe"));
		return ltd_p;
	}
	else if(0 == compare_dstring(table_name, &get_dstring_pointing_to_literal_cstring("t")))
	{
		logical_tuple_def* ltd_p = get_new_logical_tuple_def(table_name, 10);
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("id"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("u"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("v"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("w"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("x"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("y"));
		return ltd_p;
	}
	else if(0 == compare_dstring(table_name, &get_dstring_pointing_to_literal_cstring("dep")))
	{
		logical_tuple_def* ltd_p = get_new_logical_tuple_def(table_name, 10);
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("id"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("name"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("start"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("end"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("active_count"));
		push_back_new_attr_in_logical_tuple_def(ltd_p, &get_dstring_pointing_to_literal_cstring("total_count"));
		return ltd_p;
	}
	else
		return NULL;
}

int fetch_function_types_by_name(const dstring* function_name, set_op_mod aggregate_mode, void* schema_context)
{
	if(0 == case_compare_dstring(function_name, &get_dstring_pointing_to_literal_cstring("count")))
		return AGGREGATE_FUNCTION;
	else if(0 == case_compare_dstring(function_name, &get_dstring_pointing_to_literal_cstring("min")))
		return AGGREGATE_FUNCTION;
	else if(0 == case_compare_dstring(function_name, &get_dstring_pointing_to_literal_cstring("max")))
		return AGGREGATE_FUNCTION;
	else if(0 == case_compare_dstring(function_name, &get_dstring_pointing_to_literal_cstring("sum")))
		return AGGREGATE_FUNCTION;
	else if(0 == case_compare_dstring(function_name, &get_dstring_pointing_to_literal_cstring("avg")))
		return AGGREGATE_FUNCTION;
	// ----------------------------------------
	else if(0 == case_compare_dstring(function_name, &get_dstring_pointing_to_literal_cstring("substring")))
		return EXPRESSIONED_FUNCTION;
	else if(0 == case_compare_dstring(function_name, &get_dstring_pointing_to_literal_cstring("now")))
		return EXPRESSIONED_FUNCTION;
	else if(0 == case_compare_dstring(function_name, &get_dstring_pointing_to_literal_cstring("abs")))
		return EXPRESSIONED_FUNCTION;
	else if(0 == case_compare_dstring(function_name, &get_dstring_pointing_to_literal_cstring("floor")))
		return EXPRESSIONED_FUNCTION;
	else if(0 == case_compare_dstring(function_name, &get_dstring_pointing_to_literal_cstring("ceil")))
		return EXPRESSIONED_FUNCTION;
	else
		return 0;
}

int main()
{
	stream rs, ws;
	initialize_stream_for_fd(&rs, 0);
	initialize_stream_for_fd(&ws, 1);

	int error = 0;
	sql* sqlast = parse_sql(&rs, &error);

	if(sqlast)
	{
		if(sqlast->type == DQL)
		{
			schema_query_interface sqi = {
				.schema_context = NULL,
				.fetch_table_schema_by_name = fetch_table_schema_by_name,
				.fetch_function_types_by_name = fetch_function_types_by_name,
			};

			logical_plan_error error;
			logical_query_plan* lqp_p = get_logical_query_plan_for_sql(sqlast, &sqi, &error);

			if(!error)
			{
				print_logical_query_plan(lqp_p);

				delete_logical_query_plan(lqp_p);
			}
			else
				printf("plan_error = %d\n", error);
		}

		delete_sql(sqlast);
	}
	else
		printf("parse_error = %d\n", error);

	deinitialize_stream(&rs);
	deinitialize_stream(&ws);

	return 0;
}