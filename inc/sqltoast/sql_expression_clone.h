#ifndef SQL_EXPRESSION_CLONE_H
#define SQL_EXPRESSION_CLONE_H

#include<sqltoast/sql_expression.h>

// will never clone sql_dql and sql_type, and will directly copy it's pointer to the new location sharing it
// every expression first passes through custom_clone_sql_expr, and returns it's response if non-NULL
// custom_clone_sql_expr will behave as a pre-order callback
sql_expression* clone_sql_expr(const sql_expression* expr, void* custom_clone_context, sql_expression* (*custom_clone_sql_expr)(void* custom_clone_context, const sql_expression* expr));
void delete_clone_sql_expr(sql_expression* expr);

/*
	Note: clone_sql_expr, clones in the same order as pre-order traversal used by iterate_over_sql_expr
*/

// pre_ordered_exprs is an arraylist of sql_expression-s acquired/accumulated from modes making up expr in their pre-order-traversal order
// pre_ordered_names is an barebones c-array of their new named variables to use them instead, and that too in the same order as pre_ordered_exprs
sql_expression* clone_sql_expr_from_pre_ordered_naming_list(const sql_expression* expr, const arraylist* pre_ordered_exprs, const dstring* pre_ordered_names);

sql_expression* clone_sql_expr_from_pre_ordered_cloning_list(const sql_expression* expr, const arraylist* pre_ordered_exprs, const arraylist* pre_ordered_clones);

#endif