/* Registry of the JavaScript object model's documentation tables. */

#include <string.h>
#include <string>
#include <vector>
#include "jsdocreg.h"

#ifdef BUILD_JSDOCS

struct jsdoc_registry {
	std::vector<jsdoc_object_t> objects;
	const char*                 refused; /* first refused name, or NULL */
	std::string                 refused_text; /* backs refused for "object.property" */
};

jsdoc_registry_t* jsdoc_registry_new(void)
{
	return new jsdoc_registry();
}

void jsdoc_registry_free(jsdoc_registry_t* reg)
{
	delete reg;
}

size_t jsdoc_registry_count(const jsdoc_registry_t* reg)
{
	return reg->objects.size();
}

const jsdoc_object_t* jsdoc_registry_objects(const jsdoc_registry_t* reg, size_t* count)
{
	if (count != NULL)
		*count = reg->objects.size();
	return reg->objects.empty() ? NULL : &reg->objects[0];
}

bool jsdoc_registry_add(jsdoc_registry_t* reg, const jsdoc_object_t* obj)
{
	if (obj->name == NULL) {
		if (reg->refused == NULL)
			reg->refused = "(unnamed)";
		return false;
	}
	for (size_t i = 0; i < reg->objects.size(); i++) {
		if (strcmp(reg->objects[i].name, obj->name) == 0) {
			if (reg->refused == NULL)
				reg->refused = obj->name;
			return false;
		}
	}
	for (const jsSyncPropertySpec* d = obj->doc_props; d != NULL && d->name != NULL; d++)
		for (const jsSyncPropertySpec* p = obj->props; p != NULL && p->name != NULL; p++)
			if (strcmp(d->name, p->name) == 0) {
				if (reg->refused == NULL) {
					reg->refused_text = std::string(obj->name) + "." + d->name;
					reg->refused = reg->refused_text.c_str();
				}
				return false;
			}
	for (const jsSyncMethodSpec* d = obj->doc_methods; d != NULL && d->name != NULL; d++)
		for (const jsSyncMethodSpec* m = obj->methods; m != NULL && m->name != NULL; m++)
			if (strcmp(d->name, m->name) == 0) {
				if (reg->refused == NULL) {
					reg->refused_text = std::string(obj->name) + "." + d->name;
					reg->refused = reg->refused_text.c_str();
				}
				return false;
			}
	reg->objects.push_back(*obj);
	return true;
}

const char* jsdoc_registry_refused(const jsdoc_registry_t* reg)
{
	return reg->refused;
}

static size_t doc_table_length(const jsSyncPropertySpec* t)
{
	size_t n = 0;

	while (t != NULL && t[n].name != NULL)
		n++;
	return n;
}

size_t jsdoc_property_count(const jsdoc_object_t* obj)
{
	return doc_table_length(obj->props) + doc_table_length(obj->doc_props);
}

const char* jsdoc_prop_type_name(int type)
{
	switch (type) {
		case JSDOC_TYPE_STRING:  return "string";
		case JSDOC_TYPE_NUMBER:  return "number";
		case JSDOC_TYPE_BOOLEAN: return "boolean";
		case JSDOC_TYPE_OBJECT:  return "object";
		case JSDOC_TYPE_ARRAY:   return "array";
		case JSDOC_TYPE_DATE:    return "date";
	}
	return NULL;
}

int jsdoc_normalize_ver(int ver)
{
	return ver < 10000 ? ver * 100 : ver; /* as main.cpp does for the in-source versions */
}

static bool takes_slot(const jsdoc_object_t* obj, size_t i)
{
	return obj->props[i].desc == NULL && (obj->props[i].flags & JSPROP_ENUMERATE);
}

static size_t table_length(const jsdoc_object_t* obj)
{
	size_t n = 0;

	while (obj->props != NULL && obj->props[n].name != NULL)
		n++;
	return n;
}

size_t jsdoc_desc_array_length(const jsdoc_object_t* obj)
{
	size_t n = 0;

	while (obj->prop_descs != NULL && n < obj->prop_desc_count && obj->prop_descs[n] != NULL)
		n++;
	return n;
}

size_t jsdoc_desc_slots(const jsdoc_object_t* obj)
{
	size_t slots = 0;

	for (size_t i = 0, n = table_length(obj); i < n; i++)
		if (takes_slot(obj, i))
			slots++;
	return slots;
}

const char* jsdoc_property_desc(const jsdoc_object_t* obj, size_t index)
{
	size_t slot = 0;

	if (index >= table_length(obj))
		return NULL;
	if (obj->props[index].desc != NULL)
		return obj->props[index].desc;
	if (obj->prop_descs == NULL || !takes_slot(obj, index))
		return NULL;
	/* the positional descriptions go, in order, to the enumerable
	 * properties that have no description of their own */
	for (size_t i = 0; i < index; i++)
		if (takes_slot(obj, i))
			slot++;
	return slot < obj->prop_desc_count ? obj->prop_descs[slot] : NULL;
}

static jsdoc_registry& global_registry(void)
{
	static jsdoc_registry reg;
	static bool           built;

	if (!built) {
		/* the logical order of the object model reference: the order the page and its index read in */
		js_register_global_docs(&reg);
		js_register_internal_docs(&reg);
		js_register_system_docs(&reg);
		js_register_server_docs(&reg);
		js_register_client_docs(&reg);
		js_register_bbs_docs(&reg);
		js_register_console_docs(&reg);
		js_register_msg_area_docs(&reg);
		js_register_file_area_docs(&reg);
		js_register_xtrn_area_docs(&reg);
		js_register_user_docs(&reg);
		js_register_msgbase_docs(&reg);
		js_register_filebase_docs(&reg);
		js_register_file_docs(&reg);
		js_register_archive_docs(&reg);
		js_register_queue_docs(&reg);
		js_register_socket_docs(&reg);
		js_register_mqtt_docs(&reg);
		js_register_sqlite_docs(&reg);
		js_register_com_docs(&reg);
		js_register_conio_docs(&reg);
		js_register_cryptcon_docs(&reg);
		js_register_cryptkeyset_docs(&reg);
		js_register_cryptcert_docs(&reg);
		js_register_uifc_docs(&reg);
		built = true;
	}
	return reg;
}

bool jsdoc_registry_ok(const char** dupname)
{
	jsdoc_registry& reg = global_registry();

	if (dupname != NULL)
		*dupname = reg.refused;
	return reg.refused == NULL;
}

const jsdoc_object_t* js_docs_registry(size_t* count)
{
	jsdoc_registry& reg = global_registry();

	if (count != NULL)
		*count = reg.objects.size();
	return reg.objects.empty() ? NULL : &reg.objects[0];
}

const char* jsdoc_type_name(int jstype)
{
	switch (jstype) {
		case JSTYPE_VOID:
			return "void";
		case JSTYPE_OBJECT:
			return "object";
		case JSTYPE_FUNCTION:
			return "function";
		case JSTYPE_STRING:
			return "string";
		case JSTYPE_NUMBER:
			return "number";
		case JSTYPE_BOOLEAN:
			return "boolean";
		case JSTYPE_NULL:
			return "null";
		case JSTYPE_ARRAY:
			return "array";
		case JSTYPE_UNDEF:
			return "undefined";
		case JSTYPE_ALIAS:
			return "alias";
	}
	return "unknown";
}

#endif /* BUILD_JSDOCS */
