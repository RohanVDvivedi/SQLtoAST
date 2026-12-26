#ifndef SQL_EXPRESSION_HASHMAP_H
#define SQL_EXPRESSION_HASHMAP_H

#include<sqltoast/sql_expression.h>

#include<cutlery/hashmap.h>
#include<cutlery/linkedlist.h>

typedef struct sql_expression_hashed_entry sql_expression_hashed_entry;
struct sql_expression_hashed_entry
{
	sql_expression* key_expr;
	unsigned int owns_key_expr:1;
	unsigned int is_key_expr_cloned:1;

	llnode embed_node_for_sql_expression_hashmap;

	// attributes for the user below

	void* value;
};

void initialize_sql_expression_hashed_entry(sql_expression_hashed_entry* expr_map_ent, sql_expression* key_expr, unsigned int owns_key_expr, unsigned int is_key_expr_cloned);
sql_expression_hashed_entry* get_new_sql_expression_hashed_entry(sql_expression* key_expr, unsigned int owns_key_expr, unsigned int is_key_expr_cloned);

// below 2 functions will delete_clone_sql_expr() only if the owns_key_expr is set
void deinitialize_sql_expression_hashed_entry(sql_expression_hashed_entry* expr_map_ent);
void delete_sql_expression_hashed_entry(sql_expression_hashed_entry* expr_map_ent);

void initialize_sql_expression_hashmap(hashmap* expr_map, cy_uint initial_bucket_count);

// remaining methods do not matter much, you can just use it as a cutlery hashmap

// utility function to find matching sections in an expression from the hashmap

void matching_keys_from_sql_expression_hashmap(sql_expression* expr, const hashmap* expr_map, arraylist* matching_sub_expr, arraylist* matching_expr_map_entries);

#endif