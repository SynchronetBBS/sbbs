/* Unit tests for the JS documentation registry (BUILD_JSDOCS builds only).
 * Built by "make RELEASE=1 BUILD_JSDOCS=1 gcc.linux.x64.exe.release-jsdocs/jsdocreg_test"
 * (adjust the directory for other platforms); links libsbbs. */

#include <stdio.h>
#include <string.h>
#include <string>

#include "jsdocreg.h"

#ifndef BUILD_JSDOCS
#error jsdocreg_test requires BUILD_JSDOCS
#endif

static int checks;
static int failures;

static void check(bool cond, const char* what)
{
	checks++;
	if (!cond) {
		failures++;
		printf("FAIL: %s\n", what);
	}
}

static bool same(const char* a, const char* b)
{
	if (a == NULL || b == NULL)
		return a == b;
	return strcmp(a, b) == 0;
}

static jsSyncPropertySpec props4[] = {
	{"a", 0, JSPROP_ENUMERATE, 310, NULL},
	{"b", 1, JSPROP_ENUMERATE, 310, NULL},
	{"c", 2, JSPROP_ENUMERATE, 310, "spec c"},
	{"d", 3, JSPROP_ENUMERATE, 310, NULL},
	{0}
};

static void test_desc_from_array(void)
{
	static const char* const descs[] = {"arr a", "arr b", "arr c", "arr d"};
	jsdoc_object_t           o = {"t", NULL, 0, props4, NULL, NULL, NULL, descs, 4};

	check(same(jsdoc_property_desc(&o, 1), "arr b"), "desc_from_array: index 1 comes from the array");
	check(same(jsdoc_property_desc(&o, 3), "arr c"), "desc_from_array: a property with its own desc consumes no array slot");
}

static void test_spec_desc_wins(void)
{
	static const char* const descs[] = {"arr a", "arr b", "arr c", "arr d"};
	jsdoc_object_t           o = {"t", NULL, 0, props4, NULL, NULL, NULL, descs, 4};

	check(same(jsdoc_property_desc(&o, 2), "spec c"), "spec_desc_wins: the spec's own desc beats the array");
}

static void test_short_array_is_null(void)
{
	static const char* const descs[] = {"arr a", "arr b"};
	jsdoc_object_t           o = {"t", NULL, 0, props4, NULL, NULL, NULL, descs, 2};

	check(same(jsdoc_property_desc(&o, 1), "arr b"), "short_array_is_null: in range");
	check(jsdoc_property_desc(&o, 3) == NULL, "short_array_is_null: index past the array is NULL");
}

static void test_no_array_is_null(void)
{
	jsdoc_object_t o = {"t", NULL, 0, props4, NULL, NULL, NULL, NULL, 0};

	check(jsdoc_property_desc(&o, 0) == NULL, "no_array_is_null: NULL");
}

static void test_duplicate_name_rejected(void)
{
	jsdoc_registry_t* reg = jsdoc_registry_new();
	jsdoc_object_t    o = {"x", NULL, 0, NULL, NULL, NULL, NULL, NULL, 0};

	check(reg != NULL, "duplicate_name_rejected: new");
	check(jsdoc_registry_add(reg, &o), "duplicate_name_rejected: first add");
	check(!jsdoc_registry_add(reg, &o), "duplicate_name_rejected: second add refused");
	check(jsdoc_registry_count(reg) == 1, "duplicate_name_rejected: count stays 1");
	jsdoc_registry_free(reg);
}

static void test_registry_objects(void)
{
	jsdoc_registry_t*     reg = jsdoc_registry_new();
	jsdoc_object_t        a = {"a", NULL, 0, NULL, NULL, NULL, NULL, NULL, 0};
	jsdoc_object_t        b = {"b", NULL, 0, NULL, NULL, NULL, NULL, NULL, 0};
	size_t                n = 99;
	const jsdoc_object_t* objs = jsdoc_registry_objects(reg, &n);

	check(objs == NULL && n == 0, "registry_objects: an empty registry has no objects");
	jsdoc_registry_add(reg, &a);
	jsdoc_registry_add(reg, &b);
	objs = jsdoc_registry_objects(reg, &n);
	check(objs != NULL && n == 2, "registry_objects: two objects");
	check(objs != NULL && n == 2 && strcmp(objs[0].name, "a") == 0 && strcmp(objs[1].name, "b") == 0,
	    "registry_objects: in registration order");
	jsdoc_registry_free(reg);
}

static void test_kind(void)
{
	jsdoc_registry_t*     reg = jsdoc_registry_new();
	jsdoc_object_t        a = {"a", NULL, 0, NULL, NULL, NULL, NULL, NULL, 0};
	jsdoc_object_t        b = {"b", NULL, 0, NULL, NULL, NULL, NULL, NULL, 0};
	jsdoc_object_t        c = {"c", NULL, 0, NULL, NULL, NULL, NULL, NULL, 0};
	size_t                n = 0;
	const jsdoc_object_t* objs;

	b.kind = JSDOC_KIND_CLASS;
	c.kind = JSDOC_KIND_ARRAY;
	jsdoc_registry_add(reg, &a);
	jsdoc_registry_add(reg, &b);
	jsdoc_registry_add(reg, &c);
	objs = jsdoc_registry_objects(reg, &n);
	check(n == 3 && objs[0].kind == JSDOC_KIND_OBJECT, "kind: an object that sets none is a plain object");
	check(n == 3 && objs[1].kind == JSDOC_KIND_CLASS && objs[2].kind == JSDOC_KIND_ARRAY, "kind: class and array are kept");
	jsdoc_registry_free(reg);
}

static jsSyncPropertySpec props_real[] = {
	{"a", 0, JSPROP_ENUMERATE, 310, "real a"},
	{0}
};

static jsSyncPropertySpec props_doc[] = {
	{"b", 0, JSPROP_ENUMERATE, 310, "doc b"},
	{0}
};

static jsSyncPropertySpec props_doc_dup[] = {
	{"b", 0, JSPROP_ENUMERATE, 310, "doc b"},
	{"a", 0, JSPROP_ENUMERATE, 310, "doc a"},
	{0}
};

static void test_doc_props(void)
{
	jsdoc_registry_t* reg = jsdoc_registry_new();
	jsdoc_object_t    o = {"t", NULL, 0, props_real, NULL, NULL, NULL, NULL, 0, props_doc};
	jsdoc_object_t    dup = {"u", NULL, 0, props_real, NULL, NULL, NULL, NULL, 0, props_doc_dup};
	jsdoc_object_t    only_doc = {"v", NULL, 0, NULL, NULL, NULL, NULL, NULL, 0, props_doc};

	check(jsdoc_property_count(&o) == 2, "doc_props: count includes the doc-only table");
	check(jsdoc_property_count(&only_doc) == 1, "doc_props: an object may have only doc-only properties");
	check(jsdoc_registry_add(reg, &o), "doc_props: distinct names are accepted");
	check(jsdoc_registry_add(reg, &only_doc), "doc_props: a NULL props table with doc_props is accepted");
	check(!jsdoc_registry_add(reg, &dup), "doc_props: a name in both tables is refused");
	check(jsdoc_registry_count(reg) == 2, "doc_props: the refused object is not added");
	check(jsdoc_registry_refused(reg) != NULL && strcmp(jsdoc_registry_refused(reg), "u.a") == 0,
	    "doc_props: the refusal names object and property (u.a)");
	jsdoc_registry_free(reg);
}

static jsSyncMethodSpec methods_real[] = {
	{"m", NULL, 0, JSTYPE_VOID, "args", "real m", 310},
	{0}
};

static jsSyncMethodSpec methods_doc[] = {
	{"n", NULL, 0, JSTYPE_VOID, "args", "doc n", 310},
	{0}
};

static jsSyncMethodSpec methods_doc_dup[] = {
	{"m", NULL, 0, JSTYPE_VOID, "args", "doc m", 310},
	{0}
};

static void test_doc_methods(void)
{
	jsdoc_registry_t* reg = jsdoc_registry_new();
	jsdoc_object_t    o = {"t", NULL, 0, NULL, methods_real, NULL, NULL, NULL, 0, NULL, methods_doc};
	jsdoc_object_t    dup = {"u", NULL, 0, NULL, methods_real, NULL, NULL, NULL, 0, NULL, methods_doc_dup};
	jsdoc_object_t    only_doc = {"v", NULL, 0, NULL, NULL, NULL, NULL, NULL, 0, NULL, methods_doc};

	check(jsdoc_registry_add(reg, &o), "doc_methods: distinct names are accepted");
	check(jsdoc_registry_add(reg, &only_doc), "doc_methods: a NULL methods table with doc_methods is accepted");
	check(!jsdoc_registry_add(reg, &dup), "doc_methods: a name in both tables is refused");
	check(jsdoc_registry_count(reg) == 2, "doc_methods: the refused object is not added");
	check(jsdoc_registry_refused(reg) != NULL && strcmp(jsdoc_registry_refused(reg), "u.m") == 0,
	    "doc_methods: the refusal names object and method (u.m)");
	jsdoc_registry_free(reg);
}

static void test_type_names(void)
{
	check(jsdoc_prop_type_name(JSDOC_TYPE_STRING) != NULL && strcmp(jsdoc_prop_type_name(JSDOC_TYPE_STRING), "string") == 0, "type_names: string");
	check(strcmp(jsdoc_prop_type_name(JSDOC_TYPE_NUMBER), "number") == 0, "type_names: number");
	check(strcmp(jsdoc_prop_type_name(JSDOC_TYPE_BOOLEAN), "boolean") == 0, "type_names: boolean");
	check(strcmp(jsdoc_prop_type_name(JSDOC_TYPE_OBJECT), "object") == 0, "type_names: object");
	check(strcmp(jsdoc_prop_type_name(JSDOC_TYPE_ARRAY), "array") == 0, "type_names: array");
	check(strcmp(jsdoc_prop_type_name(JSDOC_TYPE_DATE), "date") == 0, "type_names: date");
	check(jsdoc_prop_type_name(JSDOC_TYPE_NONE) == NULL, "type_names: none has no name");
	check(jsdoc_prop_type_name(250) == NULL, "type_names: an unknown value has no name");
}

static jsSyncPropertySpec props_alias[] = {
	{"a", 0, JSPROP_ENUMERATE, 310, NULL},
	{"alias_of_a", 0, 0, 310, NULL},         /* not enumerable: the run-time never lists it */
	{"b", 1, JSPROP_ENUMERATE, 310, NULL},
	{0}
};

static void test_non_enumerable_consumes_no_slot(void)
{
	static const char* const descs[] = {"arr a", "arr b"};
	jsdoc_object_t           o = {"t", NULL, 0, props_alias, NULL, NULL, NULL, descs, 2};

	check(same(jsdoc_property_desc(&o, 0), "arr a"), "non_enumerable: first");
	check(jsdoc_property_desc(&o, 1) == NULL, "non_enumerable: the alias has no description");
	check(same(jsdoc_property_desc(&o, 2), "arr b"), "non_enumerable: the next property gets the next slot");
}

static void test_bounds_and_slots(void)
{
	static const char* const descs[] = {"arr a", "arr b", "arr c"};
	jsdoc_object_t           o = {"t", NULL, 0, props_alias, NULL, NULL, NULL, descs, 3};

	check(jsdoc_property_desc(&o, 3) == NULL, "bounds: the sentinel index has no description");
	check(jsdoc_property_desc(&o, 99) == NULL, "bounds: an index past the table has no description");
	check(jsdoc_desc_slots(&o) == 2, "slots: two properties take a positional description");
	check(jsdoc_desc_array_length(&o) == 3, "slots: the array has three entries");
	check(jsdoc_desc_array_length(&o) > jsdoc_desc_slots(&o), "slots: the array is longer than the slots");
	{
		static const char* const nul[] = {"x", NULL, "y"};
		jsdoc_object_t           n = {"t", NULL, 0, props_alias, NULL, NULL, NULL, nul, 3};
		check(jsdoc_desc_array_length(&n) == 1, "slots: the array ends at the first NULL");
	}
	o.props = NULL;
	check(jsdoc_desc_slots(&o) == 0, "slots: a NULL table has none");
}

static void test_normalize_ver(void)
{
	check(jsdoc_normalize_ver(313) == 31300, "normalize_ver: 313 -> 31300");
	check(jsdoc_normalize_ver(31300) == 31300, "normalize_ver: 31300 unchanged");
	check(jsdoc_normalize_ver(0) == 0, "normalize_ver: 0 unchanged");
	check(jsdoc_normalize_ver(9999) == 999900, "normalize_ver: 9999 -> 999900");
	check(jsdoc_normalize_ver(10000) == 10000, "normalize_ver: 10000 unchanged");
}


static std::string sig_norm(const char* usage, size_t* nforms = NULL)
{
	jsdocsig_usage_t u;
	std::string err;

	if (!jsdocsig_parse(usage, err, u))
		return "ERR: " + err;
	if (nforms != NULL)
		*nforms = u.forms.size();
	return jsdocsig_text(u);
}

static void test_signature_parse(void)
{
	jsdocsig_usage_t u;
	std::string err;
	size_t n = 0;

	check(sig_norm("a, b") == "a, b", "sig: plain arguments");
	check(sig_norm("[a] [,b]") == "[a] [,b]", "sig: optional arguments");
	check(sig_norm("[a,] b") == "[a] b", "sig: a trailing comma inside brackets is normalized");
	check(sig_norm("a, [b]") == "a [,b]", "sig: an optional after a plain argument");
	check(sig_norm("[number a=1 [,string b]]") == "[number a=1] [,string b]", "sig: nested optionals are flattened");
	check(sig_norm("[bool by_offset=false,] number|string n [,bool e=true]") == "[bool by_offset=false] number|string n [,bool e=true]", "sig: typed, defaulted, unioned");
	check(sig_norm("") == "", "sig: empty usage");
	check(sig_norm(NULL) == "", "sig: NULL usage");
	check(sig_norm("a or b, c", &n) == "a or b, c" && n == 2, "sig: two forms");

	check(jsdocsig_parse("[time=*current*] [,string fmt=%c]", err, u), "sig: placeholder default parses");
	check(u.forms[0][0].name == "time" && u.forms[0][0].deflt == "current" && u.forms[0][0].placeholder && u.forms[0][0].optional, "sig: *word* is a placeholder default");
	check(u.forms[0][1].type == "string" && u.forms[0][1].deflt == "%c" && !u.forms[0][1].placeholder, "sig: a literal default");
	check(jsdocsig_parse("string path/filename, files...", err, u) && u.forms[0][0].name == "path/filename" && u.forms[0][1].rest && u.forms[0][1].name == "files", "sig: a/b names and rest");
	check(jsdocsig_parse("number x=a b c", err, u) && u.forms[0][0].deflt == "a b c", "sig: a default may contain spaces");
	check(jsdocsig_parse("[string mode='r|w']", err, u) && u.forms[0][0].deflt == "'r|w'", "sig: a default may contain |");

	check(sig_norm("[a").substr(0, 4) == "ERR:", "sig: unclosed bracket fails");
	check(sig_norm("a]").substr(0, 4) == "ERR:", "sig: stray ] fails");
	check(sig_norm("[]").substr(0, 4) == "ERR:", "sig: empty brackets fail");
	check(sig_norm("a, , b").substr(0, 4) == "ERR:", "sig: empty argument fails");
	check(sig_norm("value(s)").substr(0, 4) == "ERR:", "sig: bad name fails");
	check(sig_norm("<i>x</i>").substr(0, 4) == "ERR:", "sig: HTML fails");
	check(sig_norm("a b c").substr(0, 4) == "ERR:", "sig: three words fail");
}

int main(void)
{
	test_signature_parse();
	test_normalize_ver();
	test_doc_props();
	test_doc_methods();
	test_type_names();
	test_bounds_and_slots();
	test_non_enumerable_consumes_no_slot();
	test_desc_from_array();
	test_spec_desc_wins();
	test_short_array_is_null();
	test_no_array_is_null();
	test_duplicate_name_rejected();
	test_registry_objects();
	test_kind();
	printf("checks run: %d, failures: %d\n", checks, failures);
	return failures != 0;
}
