#ifndef SQL_EXPRESSION_HASHMAP_H
#define SQL_EXPRESSION_HASHMAP_H

#include<sqltoast/sql_expression.h>

#include<cutlery/hashmap.h>
#include<cutlery/linkedlist.h>

typedef struct sql_expression_hashed_entry sql_expression_hashed_entry;
struct sql_expression_hashed_entry
{
	cy_uint hash_value;

	sql_expression* key_expr;

	void* value;

	llnode embed_node_for_sql_expression_hashmap;
};

void initialize_sql_expression_hashed_entry(sql_expression_hashed_entry* expr_map_ent, sql_expression* key_expr);

sql_expression_hashed_entry* get_new_sql_expression_hashed_entry(sql_expression* key_expr);

void initialize_sql_expression_hashmap(hashmap* expr_map, cy_uint initial_bucket_count);

// remaining methods do not matter much, you can just use it as a cutlery hashmap

#endif