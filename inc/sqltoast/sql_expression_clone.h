#ifndef SQL_EXPRESSION_ITER_H
#define SQL_EXPRESSION_ITER_H

#include<sqltoast/sql_expression.h>

// will never clone sql_dql and sql_type, and will directly copy it's pointer to the new location sharing it
// every expression first passes through custom_clone_sql_expr, and returns it's response if non-NULL
// custom_clone_sql_expr will behave as a pre-order callback
sql_expression* clone_sql_expr(const sql_expression* expr, void* custom_clone_context, sql_expression* (*custom_clone_sql_expr)(void* custom_clone_context, const sql_expression* expr));
void delete_clone_sql_expr(sql_expression* expr);

#endif