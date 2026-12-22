#ifndef SQL_LOGICAL_PLAN_H
#define SQL_LOGICAL_PLAN_H

#include<sqltoast/sqltoast.h>

#include<cutlery/dstring.h>

typedef struct schema_query_interface schema_query_interface;
struct schema_query_interface
{
	void* schema_context;

	// return NULL if such a table does not exists
	void* (*fetch_table_handle_by_name)(const dstring* table_name, void* schema_context);
	uint32_t (*get_column_count_for_fetched_table_handle)(void* table_handle, void* schema_context);
	void* (*fetch_column_handle_for_fetched_table_handle_by_column_name)(void* table_handle, const dstring* column_name, void* schema_context);
	void* (*fetch_column_handle_for_fetched_table_handle_by_index)(void* table_handle, uint32_t index, void* schema_context); // index < get_column_count_*
	uint32_t (*get_index_for_column_in_table)(void* table_handle, void* column_handle, void* schema_context);

	// return NULL if such a function does not exists
	void* (*fetch_function_handle_by_name)(const dstring* function_name, void* schema_context);
	int (*is_aggregate_function_for_fetched_function_handle)(void* function_handle, void* schema_context);
	uint32_t (*get_param_count_for_fetched_function_handle)(void* function_handle, void* schema_context);
};

typedef enum logical_operator_type logical_operator_type;
enum logical_operator_type
{
	// source operator
	TABLE_SCAN_LOGI_OP,            // logical_tuple_def same as table, values in it becomes NULL

	// unary operators
	SELECTION_LOGI_OP,             // logical_tuple_def same as input, values in it becomes NULL
	PROJECTION_LOGI_OP,            // logical_tuple_def same as projection names in AS clause, values in it becomes expression that outputs it
	RENAME_LOGI_OP,                // logical_tuple_def same as projection names in AS clause, values in it becomes NULL

	// aggregation operator
	AGGREGATION_LOGI_OP,           // logical_tuple_def same as key concatenated with aggregation values, values in it becomes cloned aggregation function expressions

	// sort operator
	SORT_LOGI_OP,                  // logical_tuple_def same as input, values in it becomes NULL

	// UNIQUE and DISTINCT are aliases, takes a stream of input and output their unique rows
	// can be implemented using a special case of aggregation operator
	DISTINCT_LOGI_OP,             // logical_tuple_def same as input, values in it becomes NULL

	// binary operators
	// always with conditon, unless the condition is NULL, then it becomes cross join
	INNER_JOIN_LOGI_OP,           // logical_tuple_def same as input1 concatenated with input2, values in it becomes NULL, same for all 4 joins below
	LEFT_JOIN_LOGI_OP,
	RIGHT_JOIN_LOGI_OP,
	FULL_JOIN_LOGI_OP,

	// outputs only the left side
	SEMI_JOIN_LOGI_OP,            // logical_tuple_def same as left input, values in it becomes NULL
	ANTI_JOIN_LOGI_OP,

	// set operations
	UNION_LOGI_OP,                // logical_tuple_def same as table, values in it becomes NULL
	INTERSECT_LOGI_OP,            // logical_tuple_def same as table, values in it becomes NULL
	EXCEPT_LOGI_OP,               // logical_tuple_def same as table, values in it becomes NULL

	// output control operators
	OFFSET_LOGI_OP,               // logical_tuple_def same as table, values in it becomes NULL
	LIMIT_LOGI_OP,                // logical_tuple_def same as table, values in it becomes NULL
};

typedef struct logical_operator logical_operator;

typedef struct table_scan_info table_scan_info;
struct table_scan_info
{
	dstring scan_name;
	void* table_handle;
};

typedef struct selection_info selection_info;
struct selection_info
{
	logical_operator* input_operator;

	sql_expression* selection_expr;
};

typedef struct projection_info projection_info;
struct projection_info
{
	logical_operator* input_operator;

	arraylist projection_exprs;
};

typedef struct column_position column_position;
struct column_position
{
	uint32_t intermediate_relation_id; // set to UINT32_MAX, if there is no join prior to this operator
	uint32_t intermediate_column_id;
};

typedef struct aggregate_call aggregate_call;
struct aggregate_call
{
	void* function_handle;

	uint32_t parameter_count;
	column_position* parameter_positions;
};

typedef struct aggregation_info aggregation_info;
struct aggregation_info
{
	logical_operator* input_operator;

	uint32_t keys_count;
	column_position* key_positions;

	arraylist aggregate_function_calls; // has pointers for aggregate_call structs
};

typedef struct sort_info sort_info;
struct sort_info
{
	logical_operator* input_operator;

	uint32_t keys_count;
	column_position* key_positions;
	unsigned int* is_key_dir_desc;
};

typedef struct distinct_info distinct_info;
struct distinct_info
{
	logical_operator* input_operator;
};

typedef struct join_info join_info;
struct join_info
{
	logical_operator* input_operator[2];

	sql_expression* join_expr;
};

typedef struct set_op_info set_op_info;
struct set_op_info
{
	logical_operator* input_operator[2];

	unsigned int is_all:1; // if is_all == 0, implies it must have a distinct output
};

typedef struct output_control_op_info output_control_op_info;
struct output_control_op_info
{
	logical_operator* input_operator;

	uint64_t count;
};

typedef struct logical_operator logical_operator;
struct logical_operator
{
	logical_operator_type type;

	union
	{
		table_scan_info table_scan_info;					// type = TABLE_SCAN_LOGI_OP
		selection_info selection_info;						// type = SELECTION_LOGI_OP
		projection_info projection_info;					// type = PROJECTION_LOGI_OP
		aggregation_info aggregation_info;					// type = AGGREGATION_LOGI_OP
		sort_info sort_info;								// type = SORT_LOGI_OP
		distinct_info distinct_info;						// type = DISTINCT_LOGI_OP
		join_info join_info;								// type = INNER_JOIN_LOGI_OP LEFT_JOIN_LOGI_OP RIGHT_JOIN_LOGI_OP FULL_JOIN_LOGI_OP SEMI_JOIN_LOGI_OP ANTI_JOIN_LOGI_OP
		set_op_info set_op_info;							// type = UNION_LOGI_OP INTERSECT_LOGI_OP EXCEPT_LOGI_OP
		output_control_op_info output_control_op_info;		// type = OFFSET_LOGI_OP LIMIT_LOGI_OP
	};
};

typedef enum logical_plan_error logical_plan_error;
enum logical_plan_error
{
	LOGICAL_PLAN_SUCCESS = 0,
	LOGICAL_PLAN_UNIDENTIFIED_TABLE = -1,
	LOGICAL_PLAN_UNIDENTIFIED_COLUMN = -2,
	LOGICAL_PLAN_UNIDENTIFIED_FUNCTION = -3,
	LOGICAL_PLAN_FUNCTION_NOT_AGGREGATE = -4,
	LOGICAL_PLAN_UNSUPPORTED_QUERY = -5,
	LOGICAL_PLAN_AGGREATION_DEPTH_TOO_HIGH = -6,
};

// returns a tree of logical operator nodes
// error == 0, implies success
logical_operator* get_logical_plan_for_dql(const sql_dql* dql, schema_query_interface* sqi, logical_plan_error* error);

// sql must be DQL
logical_operator* get_logical_plan_for_sql(const sql* sql, schema_query_interface* sqi, logical_plan_error* error);

void delete_logical_plan(logical_operator* root);

#endif