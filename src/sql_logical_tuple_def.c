#include<sqltoast/sql_logical_tuple_def.h>

#include<cutlery/cutlery_math.h>

#include<stdlib.h>

static cy_uint hash_attr_def_by_name(const void* lad_vp)
{
	const logical_attr_def* lad_p = lad_vp;
	cy_uint hash = 0;
	const unsigned char* bytes = (unsigned char*) get_byte_array_dstring(&(lad_p->name));
	for(cy_uint i = 0; i < get_char_count_dstring(&(lad_p->name)); i++)
		hash = (3 * hash + i + 5) + (((cy_uint)(bytes[i])) * 7);
	return hash;
}

static int compare_attr_defs_by_name(const void* lad1_vp, const void* lad2_vp)
{
	const logical_attr_def* lad1_p = lad1_vp;
	const logical_attr_def* lad2_p = lad2_vp;
	return compare_dstring(&(lad1_p->name), &(lad2_p->name));
}

logical_tuple_def* get_new_logical_tuple_def(const dstring* name, cy_uint initial_capacity)
{
	logical_tuple_def* ltd_p = malloc(sizeof(logical_tuple_def));

	if(!init_copy_dstring(&(ltd_p->name), name))
		exit(-1);

	if(!initialize_arraylist(&(ltd_p->attr_defs_by_pos_id), initial_capacity))
		exit(-1);

	if(!initialize_hashmap(&(ltd_p->attr_defs_by_name), ELEMENTS_AS_RED_BLACK_BST, (initial_capacity / 3) + 8, &simple_hasher(hash_attr_def_by_name), &simple_comparator(compare_attr_defs_by_name), offsetof(logical_attr_def, embed_node_by_name)))
		exit(-1);

	return ltd_p;
}

cy_uint get_attrs_count_in_logical_tuple_def(const logical_tuple_def* ltd_p)
{
	return get_element_count_arraylist(&(ltd_p->attr_defs_by_pos_id));
}

logical_attr_def* get_attr_def_by_position_from_logical_tuple_def(const logical_tuple_def* ltd_p, cy_uint position_index)
{
	return (logical_attr_def*) get_from_front_of_arraylist(&(ltd_p->attr_defs_by_pos_id), position_index);
}

logical_attr_def* get_attr_def_by_name_from_logical_tuple_def(const logical_tuple_def* ltd_p, const dstring* name)
{
	return (logical_attr_def*) find_equals_in_hashmap(&(ltd_p->attr_defs_by_name), &((const logical_attr_def){.name = get_dstring_pointing_to_dstring(name)}));
}

static inline cy_uint get_dots_count_in_identifier(const dstring* identifier, cy_uint* latest_dot_index)
{
	cy_uint dots_count = 0;

	cy_uint identifier_length = get_char_count_dstring(identifier);
	const char* identifier_bytes = get_byte_array_dstring(identifier);

	for(cy_uint i = 0; i < identifier_length; i++)
	{
		if(identifier_bytes[i] == '.')
		{
			dots_count++;
			if(latest_dot_index != NULL)
				(*latest_dot_index) = i;
		}
	}

	return dots_count;
}

logical_attr_def* get_attr_def_by_identifier_from_logical_tuple_def(const logical_tuple_def* ltd_p, const dstring* identifier)
{
	logical_attr_def* result = NULL;

	result = get_attr_def_by_name_from_logical_tuple_def(ltd_p, identifier);
	if(result != NULL)
		return result;

	if(is_prefix_of_dstring(identifier, &(ltd_p->name)) && get_char_count_dstring(identifier) > get_char_count_dstring(&(ltd_p->name)))
	{
		cy_uint identifier_length = get_char_count_dstring(identifier);
		const char* identifier_bytes = get_byte_array_dstring(identifier);

		cy_uint matched_length = get_char_count_dstring(&(ltd_p->name));

		if(identifier_bytes[matched_length] == '.')
		{
			dstring possible_attr_name = get_dstring_pointing_to(identifier_bytes + matched_length + 1, identifier_length - matched_length - 1);
			result = get_attr_def_by_name_from_logical_tuple_def(ltd_p, &possible_attr_name);
			if(result != NULL)
				return result;
		}
	}

	// after a join (or lateral matcher) the attributes are baked as "<qualifier>.<column>" hindle this case here.
	if(get_dots_count_in_identifier(identifier, NULL) == 0)
	{
		logical_attr_def* unique_match = NULL;
		cy_uint match_count = 0;
		cy_uint attr_count = get_attrs_count_in_logical_tuple_def(ltd_p);
		for(cy_uint i = 0; i < attr_count; i++)
		{
			logical_attr_def* lad_p = get_attr_def_by_position_from_logical_tuple_def(ltd_p, i);

			cy_uint dot_index = 0;
			if(get_dots_count_in_identifier(&(lad_p->name), &dot_index) != 1) // force the name to have only 1 dot contained in it
				continue;

			cy_uint name_length = get_char_count_dstring(&(lad_p->name));
			const char* name_bytes = get_byte_array_dstring(&(lad_p->name));

			if(compare_dstring(identifier, &get_dstring_pointing_to(name_bytes + dot_index + 1, name_length - dot_index - 1)) == 0)
			{
				unique_match = lad_p;
				match_count++;
				if(match_count > 1) // ambiguous, stop : resolves to nothing
					break;
			}
		}
		if(match_count == 1)
			return unique_match;
	}

	return NULL;
}

int exists_attr_in_logical_tuple_def(const logical_tuple_def* ltd_p, const logical_attr_def* lad_p)
{
	return (lad_p != NULL) && (lad_p == get_attr_def_by_position_from_logical_tuple_def(ltd_p, lad_p->position_index));
}

logical_attr_def* push_back_new_attr_in_logical_tuple_def(logical_tuple_def* ltd_p, const dstring* name)
{
	logical_attr_def* lad_p = malloc(sizeof(logical_attr_def));

	lad_p->position_index = get_attrs_count_in_logical_tuple_def(ltd_p);

	if(!init_copy_dstring(&(lad_p->name), name))
		exit(-1);

	initialize_bstnode(&(lad_p->embed_node_by_name));

	lad_p->value = NULL;

	if(is_full_arraylist(&(ltd_p->attr_defs_by_pos_id)) && !expand_arraylist(&(ltd_p->attr_defs_by_pos_id)))
		exit(-1);
	push_back_to_arraylist(&(ltd_p->attr_defs_by_pos_id), lad_p);

	if(get_bucket_count_hashmap(&(ltd_p->attr_defs_by_name)) * 1.5 < get_element_count_hashmap(&(ltd_p->attr_defs_by_name)))
		expand_hashmap(&(ltd_p->attr_defs_by_name), 1.7);
	insert_in_hashmap(&(ltd_p->attr_defs_by_name), lad_p);

	return lad_p;
}

void push_back_all_from_logical_tuple_def(logical_tuple_def* ltd_p, const logical_tuple_def* from_ltd_p, int with_from_specification)
{
	for(cy_uint i = 0; i < get_element_count_arraylist(&(from_ltd_p->attr_defs_by_pos_id)); i++)
	{
		const dstring* attr_name = &(((const logical_attr_def*) get_from_front_of_arraylist(&(from_ltd_p->attr_defs_by_pos_id), i))->name);
		if(with_from_specification)
		{
			dstring specific_attr_name;
			init_empty_dstring(&specific_attr_name, 0);
			if(!snprintf_dstring(&specific_attr_name, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(from_ltd_p->name)), printf_dstring_params(attr_name)))
				exit(-1);
			push_back_new_attr_in_logical_tuple_def(ltd_p, &specific_attr_name);
			deinit_dstring(&specific_attr_name);
		}
		else
			push_back_new_attr_in_logical_tuple_def(ltd_p, attr_name);
	}
}

logical_attr_def* push_back_new_attr_in_logical_tuple_def_dup_name_safe(logical_tuple_def* ltd_p, const dstring* name)
{
	// fail if there is one by the same name
	if(get_attr_def_by_name_from_logical_tuple_def(ltd_p, name) != NULL)
		return NULL;

	return push_back_new_attr_in_logical_tuple_def(ltd_p, name);
}

int push_back_all_from_logical_tuple_def_dup_name_safe(logical_tuple_def* ltd_p, const logical_tuple_def* from_ltd_p, int with_from_specification)
{
	for(cy_uint i = 0; i < get_element_count_arraylist(&(from_ltd_p->attr_defs_by_pos_id)); i++)
	{
		const dstring* attr_name = &(((const logical_attr_def*) get_from_front_of_arraylist(&(from_ltd_p->attr_defs_by_pos_id), i))->name);
		if(with_from_specification)
		{
			dstring specific_attr_name;
			init_empty_dstring(&specific_attr_name, 0);
			if(!snprintf_dstring(&specific_attr_name, printf_dstring_format"."printf_dstring_format, printf_dstring_params(&(from_ltd_p->name)), printf_dstring_params(attr_name)))
				exit(-1);
			if(NULL == push_back_new_attr_in_logical_tuple_def_dup_name_safe(ltd_p, &specific_attr_name))
			{
				deinit_dstring(&specific_attr_name);
				return 0;
			}
			deinit_dstring(&specific_attr_name);
		}
		else
			push_back_new_attr_in_logical_tuple_def(ltd_p, attr_name);
	}
	return 1;
}

int remove_and_delete_attr_in_logical_tuple_def(logical_tuple_def* ltd_p, logical_attr_def* lad_p)
{
	if(!exists_attr_in_logical_tuple_def(ltd_p, lad_p))
		return 0;

	cy_uint old_position_index = lad_p->position_index;

	remove_from_hashmap(&(ltd_p->attr_defs_by_name), lad_p);

	for(cy_uint i = old_position_index; i + 1 < get_element_count_arraylist(&(ltd_p->attr_defs_by_pos_id)); i++)
	{
		logical_attr_def* t_lad_p = (logical_attr_def*) get_from_front_of_arraylist(&(ltd_p->attr_defs_by_pos_id), i + 1);
		set_from_front_in_arraylist(&(ltd_p->attr_defs_by_pos_id), t_lad_p, i);
		t_lad_p->position_index = i;
	}
	pop_back_from_arraylist(&(ltd_p->attr_defs_by_pos_id));

	deinit_dstring(&(lad_p->name));
	free(lad_p);

	return 1;
}

int move_attr_to_new_position_in_logical_tuple_def(logical_tuple_def* ltd_p, logical_attr_def* lad_p, cy_uint new_position_index)
{
	if(!exists_attr_in_logical_tuple_def(ltd_p, lad_p))
		return 0;

	if(new_position_index >= get_attrs_count_in_logical_tuple_def(ltd_p))
		return 0;

	cy_uint old_position_index = lad_p->position_index;
	if(old_position_index == new_position_index)
		return 1;

	if(old_position_index > new_position_index)
	{
		for(cy_uint i = old_position_index; i > new_position_index; i--)
		{
			logical_attr_def* t_lad_p = (logical_attr_def*) get_from_front_of_arraylist(&(ltd_p->attr_defs_by_pos_id), i - 1);
			set_from_front_in_arraylist(&(ltd_p->attr_defs_by_pos_id), t_lad_p, i);
			t_lad_p->position_index = i;
		}
	}
	else
	{
		for(cy_uint i = old_position_index; i < new_position_index; i++)
		{
			logical_attr_def* t_lad_p = (logical_attr_def*) get_from_front_of_arraylist(&(ltd_p->attr_defs_by_pos_id), i + 1);
			set_from_front_in_arraylist(&(ltd_p->attr_defs_by_pos_id), t_lad_p, i);
			t_lad_p->position_index = i;
		}
	}

	set_from_front_in_arraylist(&(ltd_p->attr_defs_by_pos_id), lad_p, new_position_index);
	lad_p->position_index = new_position_index;

	return 1;
}

void delete_logical_tuple_def(logical_tuple_def* ltd_p)
{
	for(cy_uint i = 0; i < get_element_count_arraylist(&(ltd_p->attr_defs_by_pos_id)); i++)
	{
		logical_attr_def* lad_p = (logical_attr_def*) get_from_front_of_arraylist(&(ltd_p->attr_defs_by_pos_id), i);
		deinit_dstring(&(lad_p->name));
		free(lad_p);
	}

	deinit_dstring(&(ltd_p->name));
	deinitialize_arraylist(&(ltd_p->attr_defs_by_pos_id));
	deinitialize_hashmap(&(ltd_p->attr_defs_by_name));
	free(ltd_p);
}

logical_tuple_def* get_intersecting_attributes_for_logical_tuple_defs(const dstring* name, const logical_tuple_def* ltd1_p, const logical_tuple_def* ltd2_p)
{
	logical_tuple_def* ltd_p = get_new_logical_tuple_def(((name == NULL) ? &get_dstring_pointing_to_literal_cstring("") : name), get_attrs_count_in_logical_tuple_def(ltd1_p));

	for(cy_uint i = 0; i < get_attrs_count_in_logical_tuple_def(ltd1_p); i++)
	{
		logical_attr_def* cand_p = get_attr_def_by_position_from_logical_tuple_def(ltd1_p, i);
		if(get_attr_def_by_name_from_logical_tuple_def(ltd2_p, &(cand_p->name)) != NULL)
			push_back_new_attr_in_logical_tuple_def(ltd_p, &(cand_p->name));
	}

	return ltd_p;
}

#include<sqltoast/sql_expression_iter.h>

typedef struct expr_matcher_context expr_matcher_context;
struct expr_matcher_context
{
	const logical_tuple_def* ltd_p;

	arraylist* matching_sub_expr;
	arraylist* matching_attrs;
};

static traversal_status expr_matcher_pre_order_callback(const sql_expression* expr, void* context)
{
	expr_matcher_context* em_context = context;

	const logical_attr_def* matched_attr = NULL;

	if(expr->type == SQL_VAR && (matched_attr = get_attr_def_by_identifier_from_logical_tuple_def(em_context->ltd_p, &(expr->value))) != NULL)
	{
		if(is_full_arraylist(em_context->matching_sub_expr) && !expand_arraylist(em_context->matching_sub_expr))
			exit(-1);
		push_back_to_arraylist(em_context->matching_sub_expr, expr);

		if(is_full_arraylist(em_context->matching_attrs) && !expand_arraylist(em_context->matching_attrs))
			exit(-1);
		push_back_to_arraylist(em_context->matching_attrs, matched_attr);
	}

	if(matched_attr != NULL)
		return SKIP_CHILD_ITERATION;
	else
		return CONTINUE_ITERATION;
}

void matching_attrs_from_logical_tuple_def(const sql_expression* expr, const logical_tuple_def* ltd_p, arraylist* matching_sub_expr, arraylist* matching_attrs)
{
	initialize_arraylist(matching_sub_expr, 0);
	initialize_arraylist(matching_attrs, 0);

	expr_matcher_context em_context = {
		.ltd_p = ltd_p,
		.matching_sub_expr = matching_sub_expr,
		.matching_attrs = matching_attrs,
	};

	iterate_over_sql_expr(expr, expr_matcher_pre_order_callback, NULL, &em_context);
}