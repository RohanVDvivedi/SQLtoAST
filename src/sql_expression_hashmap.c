#include<sqltoast/sql_expression_hashmap.h>

#include<sqltoast/sql_expression_clone.h>

#include<sqltoast/sql_expression_merkle_hash.h>

#include<stdlib.h>

void initialize_sql_expression_hashed_entry(sql_expression_hashed_entry* expr_map_ent, sql_expression* key_expr, unsigned int owns_key_expr, unsigned int is_key_expr_cloned)
{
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

	if(are_equal_sql_expr2(ent1->key_expr, ent2->key_expr))
		return 0;
	else
		return -1;
}

static cy_uint hash_entry(const void* ent_vp)
{
	const sql_expression_hashed_entry* ent = ent_vp;
	return get_merkle_hash_for_sql_expr(ent->key_expr);
}

void initialize_sql_expression_hashmap(hashmap* expr_map, cy_uint initial_bucket_count)
{
	if(!initialize_hashmap(expr_map, ELEMENTS_AS_LINKEDLIST_INSERT_AT_HEAD, initial_bucket_count, &simple_hasher(hash_entry), &simple_comparator(compare_entry), offsetof(sql_expression_hashed_entry, embed_node_for_sql_expression_hashmap)))
		exit(-1);
}

#include<sqltoast/sql_expression_iter.h>

typedef struct expr_matcher_context expr_matcher_context;
struct expr_matcher_context
{
	const hashmap* expr_map;

	arraylist* matching_sub_expr;
	arraylist* matching_expr_map_entries;
};

static traversal_status expr_matcher_pre_order_callback(const sql_expression* expr, void* context)
{
	expr_matcher_context* em_context = context;

	sql_expression_hashed_entry expr_ent;
	initialize_sql_expression_hashed_entry(&expr_ent, (sql_expression*)expr, 0, 0); // second 0 makes no difference here

	const sql_expression_hashed_entry* matched_entry = find_equals_in_hashmap(em_context->expr_map, &expr_ent);

	if(matched_entry != NULL)
	{
		if(is_full_arraylist(em_context->matching_sub_expr) && !expand_arraylist(em_context->matching_sub_expr))
			exit(-1);
		push_back_to_arraylist(em_context->matching_sub_expr, expr);

		if(is_full_arraylist(em_context->matching_expr_map_entries) && !expand_arraylist(em_context->matching_expr_map_entries))
			exit(-1);
		push_back_to_arraylist(em_context->matching_expr_map_entries, matched_entry);
	}

	deinitialize_sql_expression_hashed_entry(&expr_ent);

	if(matched_entry != NULL)
		return SKIP_CHILD_ITERATION;
	else
		return CONTINUE_ITERATION;
}

void matching_keys_from_sql_expression_hashmap(sql_expression* expr, const hashmap* expr_map, arraylist* matching_sub_expr, arraylist* matching_expr_map_entries)
{
	initialize_arraylist(matching_sub_expr, 0);
	initialize_arraylist(matching_expr_map_entries, 0);

	expr_matcher_context em_context = {
		.expr_map = expr_map,
		.matching_sub_expr = matching_sub_expr,
		.matching_expr_map_entries = matching_expr_map_entries,
	};

	iterate_over_sql_expr(expr, expr_matcher_pre_order_callback, NULL, &em_context);
}