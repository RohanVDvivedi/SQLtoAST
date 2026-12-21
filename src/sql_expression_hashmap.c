#include<sqltoast/sql_expression_hashmap.h>

#include<sqltoast/sql_expression_clone.h>

#include<stdlib.h>

void initialize_sql_expression_hashed_entry(sql_expression_hashed_entry* expr_map_ent, sql_expression* key_expr, unsigned int owns_key_expr, unsigned int is_key_expr_cloned)
{
	// serialize it and compute the hash value
	{
		dstring str;
		init_empty_dstring(&str, 0);
		snprint_sql_expr(&str, key_expr);
		expr_map_ent->hash_value = 0;
		const unsigned char* bytes = (unsigned char*) get_byte_array_dstring(&str);
		for(cy_uint i = 0; i < get_char_count_dstring(&str); i++)
			expr_map_ent->hash_value = (3 * expr_map_ent->hash_value + i + 5) + (((cy_uint)(bytes[i])) * 7);
		deinit_dstring(&str);
	}
	expr_map_ent->key_expr = key_expr;
	expr_map_ent->owns_key_expr = !!owns_key_expr;
	expr_map_ent->is_key_expr_cloned = !!is_key_expr_cloned;
	expr_map_ent->value = NULL;
	initialize_llnode(&(expr_map_ent->embed_node_for_sql_expression_hashmap));
}

sql_expression_hashed_entry* get_new_sql_expression_hashed_entry(sql_expression* key_expr, unsigned int owns_key_expr, unsigned int is_key_expr_cloned)
{
	sql_expression_hashed_entry* expr_map_ent = malloc(sizeof(sql_expression_hashed_entry));
	if(expr_map_ent == NULL)
		exit(-1);
	initialize_sql_expression_hashed_entry(expr_map_ent, key_expr, owns_key_expr, is_key_expr_cloned);
	return expr_map_ent;
}

void deinitialize_sql_expression_hashed_entry(sql_expression_hashed_entry* expr_map_ent)
{
	if(expr_map_ent->owns_key_expr)
	{
		if(expr_map_ent->is_key_expr_cloned)
			delete_clone_sql_expr(expr_map_ent->key_expr);
		else
			delete_sql_expr(expr_map_ent->key_expr);
	}
}

void delete_sql_expression_hashed_entry(sql_expression_hashed_entry* expr_map_ent)
{
	deinitialize_sql_expression_hashed_entry(expr_map_ent);
	free(expr_map_ent);
}

static int compare_entry(const void* ent1_vp, const void* ent2_vp)
{
	const sql_expression_hashed_entry* ent1 = ent1_vp;
	const sql_expression_hashed_entry* ent2 = ent2_vp;

	// if hash_value are not equal return not equal
	if(ent1->hash_value != ent2->hash_value)
		return -1;

	// if expression pointers are same they are equal
	if(ent1->key_expr == ent2->key_expr)
		return 0;

	if(are_equal_sql_expr(ent1->key_expr, ent2->key_expr))
		return 0;
	else
		return -1;
}

static cy_uint hash_entry(const void* ent_vp)
{
	const sql_expression_hashed_entry* ent = ent_vp;
	return ent->hash_value;
}

void initialize_sql_expression_hashmap(hashmap* expr_map, cy_uint initial_bucket_count)
{
	if(!initialize_hashmap(expr_map, ELEMENTS_AS_LINKEDLIST_INSERT_AT_HEAD, initial_bucket_count, &simple_hasher(hash_entry), &simple_comparator(compare_entry), offsetof(sql_expression_hashed_entry, embed_node_for_sql_expression_hashmap)))
		exit(-1);
}