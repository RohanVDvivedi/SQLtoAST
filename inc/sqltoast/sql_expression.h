#ifndef SQL_EXPRESSION_H
#define SQL_EXPRESSION_H

#include<cutlery/dstring.h>
#include<cutlery/arraylist.h>

#include<sqltoast/sql_type.h>

#include<sqltoast/sql_dql.h>

// uncommenting this makes serialized parse tree non identical to the one reparsed
//#define FLATTEN_SQL_DIV_INTO_SQL_MUL_INV
//#define FLATTEN_SQL_SUB_INTO_SQL_NEG

typedef struct sql_dql sql_dql;

typedef enum sql_expression_type sql_expression_type;
enum sql_expression_type
{
	SQL_MUL_INV, // multiplicative inverse i.e. A^(-1)

	SQL_NEG,

	SQL_BITNOT,

	SQL_LOGNOT,

	// all operators above are unary operators

	SQL_ADD,	SQL_ADD_FLAT,
	SQL_SUB,
	SQL_MUL,	SQL_MUL_FLAT,
	SQL_DIV,
	SQL_MOD,

	SQL_GT,
	SQL_GTE,
	SQL_LT,
	SQL_LTE,
	SQL_EQ,
	SQL_NEQ, // relational operators, always binary

	SQL_BITAND,
	SQL_BITOR,
	SQL_BITXOR, // bitwise operators

	SQL_LOGAND,		SQL_LOGAND_FLAT,
	SQL_LOGOR,		SQL_LOGOR_FLAT,
	SQL_LOGXOR,		SQL_LOGXOR_FLAT, // logical operators

	SQL_LSHIFT,
	SQL_RSHIFT, // left shift and right shift on integers

	SQL_CONCAT, SQL_CONCAT_FLAT,// concatenate strings

	SQL_LIKE,

	SQL_IS,

	// all operators above are binary operators (except their flat counter parts)

	SQL_BTWN, // between operator in sql

	// all operators above are operators that take bounds as input

	SQL_IN,

	// all operators above take expression list as input

	SQL_NUM,
	SQL_STR,

	SQL_PARAMETER,

	// reflects a constant

	SQL_VAR,

	// reflects a variable, or a table accessible value

	SQL_TRUE,
	SQL_FALSE,
	// boolean sql tree nodes

	SQL_UNKNOWN,
	// unknown node

	SQL_NULL,
	// null node

	SQL_FUNCTION_CALL,

	SQL_CAST,

	SQL_SUB_QUERY,
	SQL_EXISTS,

	// case when then else statements
	SQL_CASE,
};

typedef enum sql_cmp_quantifier sql_cmp_quantifier;
enum sql_cmp_quantifier
{
	SQL_CMP_NONE,
	SQL_CMP_ANY,
	SQL_CMP_ALL,
};

/*
	int the above enum, please make sure that the next of the binary is always possibly it's flattenned version
*/

typedef struct sql_expression sql_expression;
struct sql_expression
{
	sql_expression_type type;

	// only valid if the type is in (SQL_GT, SQL_GTE, SQL_LT, SQL_LTE, SQL_EQ, SQL_NEQ)
	// this attribute makes sense only if the right is an operator of sub_query type
	sql_cmp_quantifier cmp_rhs_quantfier;

	union
	{
		// for all unary operators
		sql_expression* unary_of;

		// for all binary operators
		struct
		{
			sql_expression* left;
			union
			{
				sql_expression* right;

				sql_dql* right_sub_query; // to be used only when expr.type is any of SQL_GT,SQL_GTE,SQL_LT,SQL_LTE,SQL_EQ OR SQL_NEQ
				// and the cmp_rhs_quantfier must be SQL_CMP_ANY or SQL_CMP_ALL
			};
		};

		// for between operator
		struct
		{
			sql_expression* btwn_input;
			sql_expression* bounds[2];
		};

		// for in operator
		struct
		{
			sql_expression* in_input;

			sql_dql* in_sub_query; // if this attribute is NULL, only then check the in_expr_list
			arraylist in_expr_list;
		};

		// for SQL_*_FLAT types
		arraylist expr_list;

		// for constant or variable
		dstring value;

		// for parameter
		struct
		{
			// parsed and always has ? in the prefix
			dstring parameter_name;

			// value that this parameter got resolved into
			// this is left NULL by the parser
			sql_expression* parameter_resolution; // this attribute will not be owned by the sql_expression and you have to do all the work of setting and free it later
		};

		// for sql_function
		struct
		{
			dstring func_name; // name of the function
			set_op_mod aggregate_mode;
			arraylist param_expr_list;

			unsigned int is_aggregate:1; // this flag is user derived from the schema/execution layer, this information is not received in the serialized query
		};

		// for sql_cast
		struct
		{
			sql_expression* cast_expr;
			sql_type* cast_type;
		};

		// for sql_sub_query and sql_exists
		struct
		{
			sql_dql* sub_query;
		};

		struct
		{
			sql_expression* case_expr; // NULL, if absent

			arraylist when_exprs;

			arraylist then_exprs;

			sql_expression* else_expr; // NULL, if absent
		};
	};

	uint64_t merkle_hash; // this inits to 0, and gets computed recursively if 0 on get_merkle_hash_for_sql_expr(), this attribute must never be accessed directly
	// you can atmost set it to 0, to force a recompute of the merkle_hash for this very node

	// below 2 values are left for the user to implement
	// it can be possibly used for result of constant expresions
	// every new call will init them to 0 and NULL
	int user_meta_flags;
	void* user_meta_value;
};

void initialize_expr_list(arraylist* expr_list);
void insert_in_expr_list(arraylist* expr_list, sql_expression* expr);

sql_expression* new_unary_sql_expr(sql_expression_type type, sql_expression* unary_of);

sql_expression* new_binary_sql_expr(sql_expression_type type, sql_expression* left, sql_expression* right);

sql_expression* new_compare_sql_expr(sql_expression_type type, sql_cmp_quantifier cmp_rhs_quantfier, sql_expression* left, void* right);

sql_expression* new_between_sql_expr(sql_expression* input, sql_expression* bounds0, sql_expression* bounds1);

sql_expression* new_flat_sql_expr(sql_expression_type type, arraylist expr_list);

sql_expression* new_in_sql_expr(sql_expression* in_input, sql_dql* in_sub_query, arraylist in_expr_list);

sql_expression* new_func_sql_expr(dstring func_name, set_op_mod aggregate_mode, arraylist param_expr_list);

sql_expression* new_cast_sql_expr(sql_expression* cast_expr, sql_type* cast_type);

sql_expression* new_sub_query_sql_expr(sql_expression_type type, sql_dql* sub_query);

// for NUM, STR and VAR
sql_expression* new_valued_sql_expr(sql_expression_type type, dstring value);

// for PARAMETER
sql_expression* new_parameter_sql_expr(dstring parameter_name);

// for unknown, true, false and null
sql_expression* new_const_non_valued_sql_expr(sql_expression_type type);

sql_expression* new_case_sql_expr(sql_expression* case_expr, arraylist when_exprs, arraylist then_exprs, sql_expression* else_expr);

// the below function destroys the old tree and returns a new one
sql_expression* flatten_similar_associative_operators_in_sql_expression(sql_expression* expr);

void snprint_sql_expr(dstring* str_p, const sql_expression* expr);

int are_equal_sql_expr(const sql_expression* expr1, const sql_expression* expr2);

// make modify and compute merkle hash on the objects
int are_equal_sql_expr2(sql_expression* expr1, sql_expression* expr2);

void delete_sql_expr(sql_expression* expr);

#endif