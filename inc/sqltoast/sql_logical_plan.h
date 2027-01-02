#ifndef SQL_LOGICAL_PLAN_H
#define SQL_LOGICAL_PLAN_H

#include<sqltoast/sqltoast.h>
#include<sqltoast/sql_logical_tuple_def.h>
#include<sqltoast/sql_expression_hashmap.h>

#include<cutlery/dstring.h>
#include<cutlery/arraylist.h>
#include<cutlery/hashmap.h>

#define EXPRESSIONED_FUNCTION 1
#define AGGREGATE_FUNCTION    2

typedef struct schema_query_interface schema_query_interface;
struct schema_query_interface
{
	void* schema_context;

	// return NULL if such a table does not exists, else return information about the table schema
	logical_tuple_def* (*fetch_table_schema_by_name)(const dstring* table_name, void* schema_context);

	// return 0 if such a function does not exists, or this could not determined
	// else return any of EXPRESSIONED_FUNCTION or AGGREGATE_FUNCTION
	int (*fetch_function_types_by_name)(const dstring* function_name, set_op_mod aggregate_mode, void* schema_context);
};

typedef enum logical_operator_type logical_operator_type;
enum logical_operator_type
{
	// source operator
	TABLE_SCAN_LOGI_OP = 0,        // logical_tuple_def same as table, values in it becomes NULL
	SUB_QUERY_SCAN_LOGI_OP,        // logical_tuple_def same as sql_dql's output_def, values in it becomes NULL
	CTE_SCAN_LOGI_OP,              // logical_tuple_def same as cte's output_def, values in it becomes NULL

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

	// all 3 use only the input_operator (never left_input_operator / right_input_operator)
	LATERAL_MATCHER_LOGI_OP,      // input_operator is the correlation source, lateral_sub_query is the per-input-row correlated sub query (borrowed, not owned); logical_tuple_def same as input_operator's output concatenated with lateral_sub_query's output, values in it becomes NULL
	LATERAL_LEFT_JOIN_LOGI_OP,    // input_operator is always a LATERAL_MATCHER_LOGI_OP, join_expr (owned) is the ON condition if present; logical_tuple_def same as input_operator's output, values in it becomes NULL
	LATERAL_INNER_JOIN_LOGI_OP,   // same as LATERAL_LEFT_JOIN_LOGI_OP above
	// LATERAL_MATCHER will always be the input_operator for the LATERAL_LEFT/INNER_JOIN_LOGI_OP

	// set operations
	UNION_LOGI_OP,                // logical_tuple_def same as table, values in it becomes NULL
	INTERSECT_LOGI_OP,            // logical_tuple_def same as table, values in it becomes NULL
	EXCEPT_LOGI_OP,               // logical_tuple_def same as table, values in it becomes NULL

	// output control operators
	OFFSET_LOGI_OP,               // logical_tuple_def same as table, values in it becomes NULL
	LIMIT_LOGI_OP,                // logical_tuple_def same as table, values in it becomes NULL
};

extern char const * const logical_operator_names[];

typedef struct logical_operator logical_operator;

typedef struct aggregation_info aggregation_info;
struct aggregation_info
{
	cy_uint keys_count; // the first keys_count attributes in the output_def are keys, and have the same name as it's input_operator
	hashmap key_exprs; // expressions will be owned by the preceeding projection, but will be referenced here for ensuring the uniqueness and checking equality for them
	hashmap aggregate_function_exprs; // has pointers to actual clones sql_expressions that only takes in input params as variables from input_operator's output_def
};

typedef struct logical_plan logical_plan;

typedef struct logical_operator logical_operator;
struct logical_operator
{
	logical_operator_type type;

	union
	{
		logical_operator* input_operator;
		logical_operator* left_input_operator; // new name only for the operators that are SET operations or JOIN operations
	};
	logical_operator* right_input_operator; // is NULL, unless for INNER_JOIN_LOGI_OP, LEFT_JOIN_LOGI_OP, RIGHT_JOIN_LOGI_OP, FULL_JOIN_LOGI_OP, SEMI_JOIN_LOGI_OP, ANTI_JOIN_LOGI_OP, UNION_LOGI_OP, INTERSECT_LOGI_OP, EXCEPT_LOGI_OP

	union
	{
		sql_dql* sub_query;                         // type = SUB_QUERY_SCAN_LOGI_OP, look at it's logical_plan to find the sub_query to be scanned
		sql_dql* lateral_sub_query;                 // type = LATERAL_MATCHER_LOGI_OP, the correlated sub query scanned once per input_operator row, look at it's logical_plan to find its plan
		logical_plan* cte;                          // type = CTE_SCAN_LOGI_OP, look at it's logical_plan to find the cte to be scanned
		sql_expression* selection_expr;				// type = SELECTION_LOGI_OP -> has variables pointing to attributes in input_operator's output_def
		hashmap projection_exprs;					// type = PROJECTION_LOGI_OP -> has expressions whose variables pointing to attributes in input_operator's output_def
		aggregation_info agg_info;					// type = AGGREGATION_LOGI_OP
		arraylist sort_key_attrs;					// type = SORT_LOGI_OP -> keys are not necessarily the first keys_count number of attributes in the output, so the arraylist of those keys pointers in the output_def are placed here, sort_key_attrs[i]->value == NULL then ASC else DESC
		sql_expression* join_expr;					// type = INNER_JOIN_LOGI_OP LEFT_JOIN_LOGI_OP RIGHT_JOIN_LOGI_OP FULL_JOIN_LOGI_OP SEMI_JOIN_LOGI_OP ANTI_JOIN_LOGI_OP -> has variables pointing to attributes in both of the input_operator's output_def; also type = LATERAL_LEFT_JOIN_LOGI_OP LATERAL_INNER_JOIN_LOGI_OP (OWNED by these 2) -> has variables pointing to attributes in the input_operator's (the lateral matcher's) output_def
		unsigned int set_op_is_all:1;				// type = UNION_LOGI_OP INTERSECT_LOGI_OP EXCEPT_LOGI_OP
		sql_expression* count_expr;					// type = OFFSET_LOGI_OP LIMIT_LOGI_OP -> has variables pointing to output_def of parent_operator
	};

	logical_tuple_def* output_def; // output definition of all tuples output from this operator

	logical_plan* parent_plan; // logical plan, that this operator is part of

	cy_uint plan_index; // index of this operator in parent_plan

	int physical_execution_algorithm; // to be used by the physical planner to store whay physical plan sort/hash based to use
};

/*
	projection_exprs and aggregate_function_exprs both have value in the sql_expression_hashed_entry, that point to the attributes in output_def
	and for this logical operators the value in the attributes in the output_def point to sql_expression_hashed_entry, that holds their expression that brough these output column into existence
*/

typedef struct logical_plan logical_plan;
struct logical_plan
{
	sql_cte* cte_ref; // valid only if it is a CTE, for main query or sub_query this is absent, it must be first attribute and it's first attribute must be the name dstring

	hashmap cte_queries; // accessible CTEs defined at this level, this is a hashmap of cte_name -> logical_plan, may contain duplicates
	logical_plan* cte_stack; // chase this pointer, if the cte_queries does not resolve a cte

	logical_operator* parent_operator; // the parent operator whose sql_expression created a sub_query for this logical_plan, NULL for main_query and for main_query in the CTE

	arraylist operators; // logical_operators linked to each other

	logical_operator* output_operator; // volcano model should pull from this operator to get output tuples

	arraylist sub_queries; // need references to delete them, this is an arraylist of all logical_plan-s that are sub_queries in the operators of this logical_plan

	// -------

	bstnode embed_node_by_cte_name; // embedded node for the cte_queries hashmap
};

typedef enum logical_plan_error logical_plan_error;
enum logical_plan_error
{
	LOGICAL_PLAN_SUCCESS = 0,
	LOGICAL_PLAN_UNIDENTIFIED_TABLE = -1,
	LOGICAL_PLAN_UNIDENTIFIED_COLUMN = -2,
	LOGICAL_PLAN_UNIDENTIFIED_FUNCTION = -3,
	LOGICAL_PLAN_UNIDENTIFIED_INTERMEDIATE = -4,
	LOGICAL_PLAN_UNCOMPUTABLE_INTERMEDIATE = -5,
	LOGICAL_PLAN_UNSUPPORTED_QUERY = -6,
	LOGICAL_PLAN_AGGREATION_DEPTH_TOO_HIGH = -7,
	LOGICAL_PLAN_CTE_RECURSIVE_REFERENCE = -8,
	LOGICAL_PLAN_INTERMEDIATE_ATTRIBUTE_COUNT_MISMATCH = -9,
	LOGICAL_PLAN_UNSUPPORTED_LATERAL_JOIN = -10,
	LOGICAL_PLAN_DUPLICATE_ATTRIBUTE_NAME = -11,
};

// sql must be DQL or DML, else you surely get LOGICAL_PLAN_UNSUPPORTED_QUERY
logical_plan* get_logical_plan_for_sql(const sql* sql, const schema_query_interface* sqi, logical_plan_error* error);

void delete_logical_plan(logical_plan* lp_p);

// debug print of the whole logical query plan (main query, CTEs and sub-queries), each operator
// identified by its plan_index so the operator chain can be followed without operator pointers
void print_logical_plan(const logical_plan* lp_p);

#endif