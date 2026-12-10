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


/* ---- method usage parser ---- */

namespace {

struct sig_parser {
	const char* s;
	size_t      i;
	std::string err;

	void skip_ws() { while (s[i] == ' ' || s[i] == '\t') i++; }

	bool fail(const std::string& what)
	{
		if (err.empty())
			err = what;
		return false;
	}

	static bool name_char(char c)
	{
		return isalnum((unsigned char)c) || c == '_' || c == '.' || c == '/' || c == '-';
	}

	bool make_arg(std::string body, bool optional, std::vector<jsdocsig_arg_t>& out)
	{
		jsdocsig_arg_t a;
		size_t eq = body.find('=');
		std::string left = body.substr(0, eq), words[3];
		size_t nwords = 0, p = 0;

		if (eq != std::string::npos) {
			a.deflt = body.substr(eq + 1);
			while (!a.deflt.empty() && a.deflt[0] == ' ')
				a.deflt.erase(0, 1);
			while (!a.deflt.empty() && a.deflt[a.deflt.size() - 1] == ' ')
				a.deflt.erase(a.deflt.size() - 1);
			if (a.deflt.size() >= 3 && a.deflt[0] == '*' && a.deflt[a.deflt.size() - 1] == '*') {
				a.deflt = a.deflt.substr(1, a.deflt.size() - 2);
				a.placeholder = true;
			}
			if (a.deflt.empty())
				return fail("empty default in '" + body + "'");
		}
		while (p < left.size()) {
			while (p < left.size() && left[p] == ' ')
				p++;
			if (p >= left.size())
				break;
			size_t q = left.find(' ', p);
			if (q == std::string::npos)
				q = left.size();
			if (nwords == 3)
				return fail("too many words in '" + body + "'");
			words[nwords++] = left.substr(p, q - p);
			p = q;
		}
		if (nwords == 0)
			return fail("missing argument name");
		if (nwords > 2)
			return fail("too many words in '" + body + "'");
		a.name = words[nwords - 1];
		if (nwords == 2)
			a.type = words[0];
		if (a.name.size() > 3 && a.name.compare(a.name.size() - 3, 3, "...") == 0) {
			a.rest = true;
			a.name.erase(a.name.size() - 3);
		}
		if (a.name.empty())
			return fail("missing argument name");
		for (size_t k = 0; k < a.name.size(); k++)
			if (!name_char(a.name[k]))
				return fail(std::string("bad character '") + a.name[k] + "' in argument name '" + a.name + "'");
		for (size_t k = 0; k < a.type.size(); k++)
			if (!name_char(a.type[k]) && a.type[k] != '|')
				return fail(std::string("bad character '") + a.type[k] + "' in type '" + a.type + "'");
		if (nwords == 2 && (a.type[0] == '|' || a.type[a.type.size() - 1] == '|'))
			return fail("bad type '" + a.type + "'");
		a.optional = optional;
		out.push_back(a);
		return true;
	}

	/* A run of arguments and bracket groups, up to ']' (depth > 0) or the end/" or ". */
	bool seq(int depth, std::vector<jsdocsig_arg_t>& out)
	{
		bool first = true;

		for (;;) {
			skip_ws();
			if (s[i] == ',') {
				if (first && depth == 0)
					return fail("leading comma");
				i++;
				skip_ws();
				if (s[i] == '\0' || s[i] == ']' || s[i] == ',')
					if (!(s[i] == ']' && depth > 0))
						return fail("empty argument");
				if (s[i] == ']')
					continue;   /* [a,] */
			}
			first = false;
			if (s[i] == ']') {
				if (depth == 0)
					return fail("unmatched ]");
				return true;
			}
			if (s[i] == '\0')
				return depth == 0 ? true : fail("unclosed [");
			if (strncmp(s + i, "or ", 3) == 0 && depth == 0)
				return true;
			if (s[i] == '[') {
				i++;
				size_t before = out.size();
				if (!seq(depth + 1, out))
					return false;
				if (s[i] != ']')
					return fail("unclosed [");
				i++;
				if (out.size() == before)
					return fail("empty []");
				for (size_t k = before; k < out.size(); k++)
					out[k].optional = true;
				continue;
			}
			size_t st = i;
			while (s[i] != '\0' && s[i] != ',' && s[i] != ']' && s[i] != '[') {
				if (depth == 0 && s[i] == ' ' && strncmp(s + i, " or ", 4) == 0)
					break;
				i++;
			}
			std::string body(s + st, i - st);
			if (!make_arg(body, depth > 0, out))
				return false;
			if (depth == 0 && s[i] == '[' ) {
				/* a bracket group directly after a body: fine */
			}
		}
	}
};

}

bool jsdocsig_parse(const char* usage, std::string& err, jsdocsig_usage_t& out)
{
	sig_parser p;

	out.forms.clear();
	err.clear();
	if (usage == NULL)
		usage = "";
	p.s = usage;
	p.i = 0;
	for (;;) {
		std::vector<jsdocsig_arg_t> form;

		if (!p.seq(0, form)) {
			err = p.err;
			out.forms.clear();
			return false;
		}
		out.forms.push_back(form);
		p.skip_ws();
		if (p.s[p.i] == '\0')
			return true;
		if (strncmp(p.s + p.i, "or ", 3) == 0) {
			p.i += 3;
			continue;
		}
		err = "unexpected text";
		out.forms.clear();
		return false;
	}
}

std::string jsdocsig_text(const jsdocsig_usage_t& u)
{
	std::string r;

	for (size_t f = 0; f < u.forms.size(); f++) {
		if (f > 0)
			r += " or ";
		const std::vector<jsdocsig_arg_t>& form = u.forms[f];
		for (size_t k = 0; k < form.size(); k++) {
			const jsdocsig_arg_t& a = form[k];
			std::string t;

			if (!a.type.empty())
				t = a.type + " ";
			t += a.name;
			if (a.rest)
				t += "...";
			if (!a.deflt.empty())
				t += "=" + (a.placeholder ? "*" + a.deflt + "*" : a.deflt);
			if (a.optional)
				t = k == 0 ? "[" + t + "]" : "[," + t + "]";
			if (k > 0)
				r += a.optional || (form[k - 1].optional) ? " " : ", ";
			r += t;
		}
	}
	return r;
}

#endif /* BUILD_JSDOCS */
