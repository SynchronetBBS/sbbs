/* Write the JavaScript object model's documentation tables as JSON.
 *
 * Built only with BUILD_JSDOCS.  Needs no JavaScript runtime, config
 * directory or session: it walks the static tables registered in libsbbs.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "jsdocreg.h"
#include "jsonw.h"
#include "sbbsdefs.h"
#include "build_info.h"

#ifndef BUILD_JSDOCS
#error jsdocdump requires BUILD_JSDOCS
#endif

static int fail(const char* msg, const char* object, const char* member, const char* detail)
{
	fprintf(stderr, "jsdocdump: %s", msg);
	if (object != NULL)
		fprintf(stderr, " (object %s%s%s)", object, member != NULL ? ", member " : "", member != NULL ? member : "");
	if (detail != NULL)
		fprintf(stderr, ": %s", detail);
	fputc('\n', stderr);
	return 1;
}

static void usage(void)
{
	fprintf(stderr, "usage: jsdocdump [-i indent] [-o file]\n"
	        "  Writes the JavaScript object documentation as JSON (default: stdout, indent 2)\n");
}

/* Parses every method usage; reports each failure and returns the count. */
static int check_usages(const jsdoc_object_t* objs, size_t count)
{
	int bad = 0;

	for (size_t i = 0; i < count; i++) {
		const jsdoc_object_t* o = &objs[i];
		size_t                nmeth = 0;

		while (o->methods != NULL && o->methods[nmeth].name != NULL)
			nmeth++;
		for (size_t mi = 0;; mi++) {
			const jsSyncMethodSpec* m = mi < nmeth ? &o->methods[mi] : (o->doc_methods != NULL ? &o->doc_methods[mi - nmeth] : NULL);
			jsdocsig_usage_t        su;
			std::string             err;

			if (m == NULL || m->name == NULL)
				break;
			if (!jsdocsig_parse(m->args, err, su)) {
				fprintf(stderr, "jsdocdump: %s.%s: usage \"%s\": %s\n", o->name, m->name, m->args == NULL ? "" : m->args, err.c_str());
				bad++;
			}
		}
	}
	return bad;
}

/* Emits the object; returns false on a writer error (its message is in jsonw_error()) */
static bool emit_object(jsonw_t* w, const jsdoc_object_t* o, const char** member)
{
	bool ok = true;

	*member = NULL;
	ok = ok && jsonw_begin_object(w);
	ok = ok && jsonw_key(w, "name") && jsonw_string(w, o->name);
	ok = ok && jsonw_key(w, "desc") && jsonw_string(w, o->desc);
	ok = ok && jsonw_key(w, "ver") && jsonw_int(w, jsdoc_normalize_ver(o->ver));
	ok = ok && jsonw_key(w, "kind") && jsonw_string(w, o->kind == JSDOC_KIND_CLASS ? "class" : o->kind == JSDOC_KIND_ARRAY ? "array" : "object");
	ok = ok && jsonw_key(w, "ctor") && jsonw_string(w, o->ctor);

	ok = ok && jsonw_key(w, "desc_slots") && jsonw_int(w, (int64_t)jsdoc_desc_slots(o));
	ok = ok && jsonw_key(w, "desc_array") && jsonw_int(w, (int64_t)jsdoc_desc_array_length(o));
	ok = ok && jsonw_key(w, "properties") && jsonw_begin_array(w);
	size_t ntable = 0;
	while (o->props != NULL && o->props[ntable].name != NULL)
		ntable++;
	for (size_t i = 0; ok && i < jsdoc_property_count(o); i++) {
		const bool          doc_only = i >= ntable;
		const jsSyncPropertySpec* p = doc_only ? &o->doc_props[i - ntable] : &o->props[i];
		const char*               type = jsdoc_prop_type_name(p->type);

		*member = p->name;
		ok = ok && jsonw_begin_object(w);
		ok = ok && jsonw_key(w, "name") && jsonw_string(w, p->name);
		ok = ok && jsonw_key(w, "readonly") && jsonw_bool(w, (p->flags & JSPROP_READONLY) != 0);
		ok = ok && jsonw_key(w, "enumerable") && jsonw_bool(w, (p->flags & JSPROP_ENUMERATE) != 0);
		ok = ok && jsonw_key(w, "doc_only") && jsonw_bool(w, doc_only);
		ok = ok && jsonw_key(w, "ver") && jsonw_int(w, jsdoc_normalize_ver(p->ver));
		ok = ok && jsonw_key(w, "desc") && jsonw_string(w, doc_only ? p->desc : jsdoc_property_desc(o, i));
		if (type != NULL)
			ok = ok && jsonw_key(w, "type") && jsonw_string(w, type);
		if (!doc_only) {
			/* an undocumented property sharing a tinyid with a documented one is its alias */
			const char* desc = jsdoc_property_desc(o, i);
			if (desc == NULL || *desc == '\0') {
				for (size_t k = 0; k < ntable; k++) {
					const char* kdesc = jsdoc_property_desc(o, k);
					if (k != i && o->props[k].tinyid == p->tinyid && kdesc != NULL && *kdesc != '\0') {
						ok = ok && jsonw_key(w, "alias_of") && jsonw_string(w, o->props[k].name);
						break;
					}
				}
			}
		}
		ok = ok && jsonw_end_object(w);
	}
	ok = ok && jsonw_end_array(w);

	ok = ok && jsonw_key(w, "methods") && jsonw_begin_array(w);
	size_t nmeth = 0;
	while (o->methods != NULL && o->methods[nmeth].name != NULL)
		nmeth++;
	for (size_t mi = 0; ok; mi++) {
		const jsSyncMethodSpec* m = mi < nmeth ? &o->methods[mi] : (o->doc_methods != NULL ? &o->doc_methods[mi - nmeth] : NULL);
		if (m == NULL || m->name == NULL)
			break;
		*member = m->name;
		ok = ok && jsonw_begin_object(w);
		ok = ok && jsonw_key(w, "name") && jsonw_string(w, m->name);
		ok = ok && jsonw_key(w, "nargs") && jsonw_int(w, m->nargs);
		ok = ok && jsonw_key(w, "returns") && jsonw_string(w, jsdoc_type_name(m->type));
		{
			jsdocsig_usage_t su;
			std::string      serr;

			jsdocsig_parse(m->args, serr, su);  /* already verified by check_usages() */
			ok = ok && jsonw_key(w, "args") && jsonw_string(w, jsdocsig_text(su).c_str());
			ok = ok && jsonw_key(w, "signatures") && jsonw_begin_array(w);
			for (size_t fi = 0; ok && fi < su.forms.size(); fi++) {
				ok = ok && jsonw_begin_array(w);
				for (size_t ai = 0; ok && ai < su.forms[fi].size(); ai++) {
					const jsdocsig_arg_t& a = su.forms[fi][ai];

					ok = ok && jsonw_begin_object(w);
					ok = ok && jsonw_key(w, "name") && jsonw_string(w, a.name.c_str());
					ok = ok && jsonw_key(w, "type") && jsonw_string(w, a.type.c_str());
					ok = ok && jsonw_key(w, "optional") && jsonw_bool(w, a.optional);
					if (!a.deflt.empty()) {
						ok = ok && jsonw_key(w, "default") && jsonw_string(w, a.deflt.c_str());
						ok = ok && jsonw_key(w, "placeholder") && jsonw_bool(w, a.placeholder);
					}
					ok = ok && jsonw_key(w, "rest") && jsonw_bool(w, a.rest);
					ok = ok && jsonw_end_object(w);
				}
				ok = ok && jsonw_end_array(w);
			}
			ok = ok && jsonw_end_array(w);
		}
		ok = ok && jsonw_key(w, "desc") && jsonw_string(w, m->desc);
		ok = ok && jsonw_key(w, "ver") && jsonw_int(w, jsdoc_normalize_ver(m->ver));
		if (m->type == JSTYPE_ALIAS && m->call != NULL) {
			/* the real method (table or doc-only) sharing this alias's function */
			for (size_t k = 0;; k++) {
				const jsSyncMethodSpec* c = k < nmeth ? &o->methods[k] : (o->doc_methods != NULL ? &o->doc_methods[k - nmeth] : NULL);

				if (c == NULL || c->name == NULL)
					break;
				if (c->type != JSTYPE_ALIAS && c->call == m->call) {
					ok = ok && jsonw_key(w, "alias_of") && jsonw_string(w, c->name);
					break;
				}
			}
		}
		ok = ok && jsonw_end_object(w);
	}
	ok = ok && jsonw_end_array(w);

	ok = ok && jsonw_key(w, "constants") && jsonw_begin_array(w);
	for (const jsConstIntSpec* c = o->consts; ok && c != NULL && c->name != NULL; c++) {
		*member = c->name;
		ok = ok && jsonw_begin_object(w);
		ok = ok && jsonw_key(w, "name") && jsonw_string(w, c->name);
		ok = ok && jsonw_end_object(w);
	}
	ok = ok && jsonw_end_array(w);

	if (o->const_groups != NULL) {
		ok = ok && jsonw_key(w, "constant_groups") && jsonw_begin_array(w);
		for (const jsdoc_const_group_t* g = o->const_groups; ok && g->title != NULL; g++) {
			ok = ok && jsonw_begin_object(w);
			ok = ok && jsonw_key(w, "title") && jsonw_string(w, g->title);
			ok = ok && jsonw_key(w, "desc") && jsonw_string(w, g->desc != NULL ? g->desc : "");
			ok = ok && jsonw_key(w, "names") && jsonw_begin_array(w);
			for (const char* const* n = g->names; ok && n != NULL && *n != NULL; n++)
				ok = ok && jsonw_string(w, *n);
			ok = ok && jsonw_end_array(w);
			ok = ok && jsonw_end_object(w);
		}
		ok = ok && jsonw_end_array(w);
	}

	ok = ok && jsonw_end_object(w);
	return ok;
}

int main(int argc, char** argv)
{
	int                   indent = 2;
	const char*           outname = NULL;
	FILE*                 fp = stdout;
	size_t                count = 0;
	const jsdoc_object_t* objs;
	jsdoc_registry_t*     merged;
	struct {
		const char* name;
		size_t      objects;
	}                     libs[4];
	size_t                nlibs = 0;
	jsonw_t*              w;
	char                  ver[16];
	int                   i;

	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-i") == 0 && i + 1 < argc)
			indent = atoi(argv[++i]);
		else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc)
			outname = argv[++i];
		else {
			usage();
			return 2;
		}
	}

	/* libsbbs's objects, then those each server library registers; one registry,
	 * so the same name registered by two libraries is refused */
	{
		static const struct {
			const char* name;
			void        (*reg)(jsdoc_registry_t*);
		} servers[] = {
			{"websrvr", websrvr_docs_register},
			{"mailsrvr", mailsrvr_docs_register},
			{"services", services_docs_register},
		};
		const jsdoc_object_t* base;
		size_t                nbase = 0, before;
		const char*           dup = NULL;

		merged = jsdoc_registry_new();
		if (merged == NULL)
			return fail("out of memory", NULL, NULL, NULL);
		base = js_docs_registry(&nbase);
		if (base == NULL || nbase == 0)
			return fail("the documentation registry is empty (libsbbs was not built with BUILD_JSDOCS?)", NULL, NULL, NULL);
		if (!jsdoc_registry_ok(&dup))
			return fail("an object was registered twice or without a name", dup, NULL, NULL);
		for (size_t k = 0; k < nbase; k++)
			jsdoc_registry_add(merged, &base[k]);
		libs[nlibs].name = "libsbbs";
		libs[nlibs++].objects = nbase;
		for (size_t k = 0; k < sizeof(servers) / sizeof(servers[0]); k++) {
			before = jsdoc_registry_count(merged);
			servers[k].reg(merged);
			libs[nlibs].name = servers[k].name;
			libs[nlibs++].objects = jsdoc_registry_count(merged) - before;
		}
		if ((dup = jsdoc_registry_refused(merged)) != NULL)
			return fail("an object was registered twice or without a name", dup, NULL, NULL);
		objs = jsdoc_registry_objects(merged, &count);
	}

	if (check_usages(objs, count) > 0)
		return fail("method usages do not parse", NULL, NULL, NULL);

	if (outname != NULL && (fp = fopen(outname, "wb")) == NULL)
		return fail("cannot open output file", NULL, NULL, outname);

	if ((w = jsonw_open_file(fp, indent)) == NULL)
		return fail("out of memory", NULL, NULL, NULL);

	snprintf(ver, sizeof(ver), "%s%c", VERSION, REVISION);
	bool        ok = jsonw_begin_object(w);
	const char* member = NULL;
	ok = ok && jsonw_key(w, "format") && jsonw_int(w, 2);
	ok = ok && jsonw_key(w, "markup") && jsonw_string(w, "markdown");
	ok = ok && jsonw_key(w, "generator") && jsonw_string(w, "jsdocdump");
	ok = ok && jsonw_key(w, "sbbs_version") && jsonw_string(w, ver);
	ok = ok && jsonw_key(w, "git_branch") && jsonw_string(w, sbbs_git_branch);
	ok = ok && jsonw_key(w, "git_hash") && jsonw_string(w, sbbs_git_hash);
	ok = ok && jsonw_key(w, "git_date") && jsonw_string(w, sbbs_git_date);
	ok = ok && jsonw_key(w, "libraries") && jsonw_begin_array(w);
	for (size_t k = 0; ok && k < nlibs; k++) {
		ok = ok && jsonw_begin_object(w);
		ok = ok && jsonw_key(w, "name") && jsonw_string(w, libs[k].name);
		ok = ok && jsonw_key(w, "objects") && jsonw_int(w, (int64_t)libs[k].objects);
		ok = ok && jsonw_end_object(w);
	}
	ok = ok && jsonw_end_array(w);
	ok = ok && jsonw_key(w, "objects") && jsonw_begin_array(w);
	for (i = 0; ok && i < (int)count; i++) {
		ok = emit_object(w, &objs[i], &member);
		if (!ok)
			break;
	}
	ok = ok && jsonw_end_array(w) && jsonw_end_object(w) && jsonw_finish(w);
	if (!ok) {
		int rc = fail("cannot write JSON", i < (int)count ? objs[i].name : NULL, member, jsonw_error(w));
		jsonw_free(w);
		if (outname != NULL) {
			struct stat st;

			fclose(fp);
			/* discard the partial file, but never a device or other special file */
			if (stat(outname, &st) == 0 && (st.st_mode & S_IFMT) == S_IFREG)
				remove(outname);
		}
		return rc;
	}
	jsonw_free(w);
	if (outname != NULL && fclose(fp) != 0)
		return fail("write error", NULL, NULL, outname);
	return 0;
}
