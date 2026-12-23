#ifndef SQL_EXPRESSION_MERKEL_HASH_H
#define SQL_EXPRESSION_MERKEL_HASH_H

#include<sqltoast/sql_expression.h>

// computes the merkel hash of the expression sub-tree rooted at expr, caching it in expr->merkel_hash
// if expr->merkel_hash is already non zero, it is returned immediately (no recomputation)
// every node starts from the init value, mixes in its own type, then merges its children in the exact same
// order as iterate_over_sql_expr / clone_sql_expr, and finally sets (and returns) its own hash
uint64_t get_merkle_hash_for_sql_expr(sql_expression* expr);

// recursively resets merkel_hash to 0 for every node in the sub-tree rooted at expr
void reset_merkle_hashes(sql_expression* expr);

#endif