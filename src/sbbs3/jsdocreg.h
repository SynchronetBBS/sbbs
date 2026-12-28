/* Registry of the JavaScript object model's documentation tables.
 *
 * Compiled only into a BUILD_JSDOCS build.  Each js_*.cpp file describes its
 * own objects by registering pointers to its static spec tables, so the tools
 * that generate documentation (jsdocdump) need no JavaScript runtime.
 */

#ifndef JSDOCREG_H_
#define JSDOCREG_H_

#include <string>
#include <vector>
#include "sbbs_api.h"

#ifdef BUILD_JSDOCS

/* Any of props/methods/consts/doc_props/doc_methods may be NULL; each table ends with a NULL
 * name.  doc_props lists properties the run-time code creates by hand (so no
 * spec table defines them): they are documented but never defined, and take no
 * entry of prop_descs. doc_methods does the same for methods that a host program
 * defines itself (e.g. the global read/write/prompt functions of jsexec). */
/* A titled, described set of an object's constants; names ends with a NULL.
 * Constants are listed by name only (the values can differ between platforms). */
typedef struct {
	const char*         title;
	const char*         desc;
	const char* const*  names;
} jsdoc_const_group_t;

/* How the page names an object: "x object", "X class" (instances made with
 * new) or "x array". Left at 0 (an object) unless set. */
typedef enum {
	JSDOC_KIND_OBJECT = 0,
	JSDOC_KIND_CLASS,
	JSDOC_KIND_ARRAY
} jsdoc_kind_t;

typedef struct {
	const char*         name;
	const char*         desc;
	int                 ver;
	jsSyncPropertySpec* props;
	jsSyncMethodSpec*   methods;
	jsConstIntSpec*     consts;
	const char*         ctor;            /* constructor description, or NULL */
	const char* const*  prop_descs;      /* positional, parallel to props; or NULL */
	size_t              prop_desc_count; /* number of entries in prop_descs */
	jsSyncPropertySpec* doc_props;       /* documentation-only properties, or NULL */
	jsSyncMethodSpec*   doc_methods;     /* documentation-only methods (func may be NULL), or NULL */
	const jsdoc_const_group_t* const_groups;  /* grouping of consts (ends with a NULL title), or NULL */
	jsdoc_kind_t        kind;            /* set after the initializer; see jsdoc_kind_t */
} jsdoc_object_t;

typedef struct jsdoc_registry jsdoc_registry_t;

DLLEXPORT jsdoc_registry_t* jsdoc_registry_new(void);
DLLEXPORT void jsdoc_registry_free(jsdoc_registry_t*);
DLLEXPORT size_t jsdoc_registry_count(const jsdoc_registry_t*);

/* Copies *obj; the strings and tables it points to are borrowed.
 * Returns false (and does not add it) if obj has no name or an object of that
 * name is already registered; the registry remembers the first such name. */
DLLEXPORT bool jsdoc_registry_add(jsdoc_registry_t*, const jsdoc_object_t* obj);

/* The first refused name (see jsdoc_registry_add), or NULL; "object.member"
 * when the same property is in both props and doc_props, or the same method
 * in both methods and doc_methods. */
DLLEXPORT const char* jsdoc_registry_refused(const jsdoc_registry_t*);

/* All objects of the registry, in the order added (NULL and *count 0 if none) */
DLLEXPORT const jsdoc_object_t* jsdoc_registry_objects(const jsdoc_registry_t*, size_t* count);

/* The number of properties of obj, in props and doc_props together */
DLLEXPORT size_t jsdoc_property_count(const jsdoc_object_t* obj);

/* "string", "number", ... for a JSDOC_TYPE_* value; NULL for NONE or unknown */
DLLEXPORT const char* jsdoc_prop_type_name(int type);

/* The run-time converts a table's short version (313) to its full form
 * (31300) wherever it records one (main.cpp); the registry reports the full
 * form so it matches what the run-time doc lists say. */
DLLEXPORT int jsdoc_normalize_ver(int ver);

/* The number of entries of prop_descs before its terminating NULL */
DLLEXPORT size_t jsdoc_desc_array_length(const jsdoc_object_t* obj);

/* The number of properties of obj that take an entry of prop_descs (enumerable,
 * no desc of their own).  More prop_descs entries than this is a defect. */
DLLEXPORT size_t jsdoc_desc_slots(const jsdoc_object_t* obj);

/* The description of property 'index' of obj: the table entry's own desc if
 * set; else the next unused entry of prop_descs, where only enumerable
 * properties without a desc of their own take one (non-enumerable ones are
 * aliases the run-time never lists) and a short array yields NULL. */
DLLEXPORT const char* jsdoc_property_desc(const jsdoc_object_t* obj, size_t index);

/* One of these per js_*.cpp file that has documented objects */
void js_register_global_docs(jsdoc_registry_t*);
void js_register_internal_docs(jsdoc_registry_t*);
void js_register_system_docs(jsdoc_registry_t*);
void js_register_server_docs(jsdoc_registry_t*);
void js_register_client_docs(jsdoc_registry_t*);
void js_register_bbs_docs(jsdoc_registry_t*);
void js_register_console_docs(jsdoc_registry_t*);
void js_register_uifc_docs(jsdoc_registry_t*);
void js_register_conio_docs(jsdoc_registry_t*);
void js_register_user_docs(jsdoc_registry_t*);
void js_register_msgbase_docs(jsdoc_registry_t*);
void js_register_filebase_docs(jsdoc_registry_t*);
void js_register_file_docs(jsdoc_registry_t*);
void js_register_archive_docs(jsdoc_registry_t*);
void js_register_queue_docs(jsdoc_registry_t*);
void js_register_socket_docs(jsdoc_registry_t*);
void js_register_mqtt_docs(jsdoc_registry_t*);
void js_register_com_docs(jsdoc_registry_t*);
void js_register_msg_area_docs(jsdoc_registry_t*);
void js_register_file_area_docs(jsdoc_registry_t*);
void js_register_xtrn_area_docs(jsdoc_registry_t*);
void js_register_sqlite_docs(jsdoc_registry_t*);
void js_register_cryptcon_docs(jsdoc_registry_t*);
void js_register_cryptcert_docs(jsdoc_registry_t*);
void js_register_cryptkeyset_docs(jsdoc_registry_t*);

/* The server libraries each register the objects their code builds at run time
 * (no FTP server: it defines none).  Exported from libwebsrvr, libmailsrvr and
 * libservices; jsdocdump links all three. */
#if !defined(_WIN32)
	#define JSDOC_SERVER_API
#elif defined(WEBSRVR_EXPORTS) || defined(MAILSRVR_EXPORTS) || defined(SERVICES_EXPORTS)
	#define JSDOC_SERVER_API __declspec(dllexport)
#else
	#define JSDOC_SERVER_API __declspec(dllimport)
#endif
JSDOC_SERVER_API void websrvr_docs_register(jsdoc_registry_t*);
JSDOC_SERVER_API void mailsrvr_docs_register(jsdoc_registry_t*);
JSDOC_SERVER_API void services_docs_register(jsdoc_registry_t*);

/* False if any registration was refused; *dupname (if not NULL) is set to the
 * first refused name.  Call after js_docs_registry(). */
DLLEXPORT bool jsdoc_registry_ok(const char** dupname);

/* All registered objects, in registration order; built on first call. */
DLLEXPORT const jsdoc_object_t* js_docs_registry(size_t* count);

/* "void", "object", "function", "string", "number", "boolean", "null",
 * "array", "undefined", "alias"; "unknown" for anything else. */
DLLEXPORT const char* jsdoc_type_name(int jstype);

/* In jsdocsig.cpp, which each program that uses it compiles in: C++ library
 * types can't cross a DLL boundary when the modules have separate heaps.
 *
 * A parsed method usage: "form or form", each form a list of arguments.
 *   arg  := "[" body "]" | body        body := [type " "] name ["=" default] ["..."]
 * "[,x]", "[x,]" and "x, [y]" all mark x optional; nested brackets flatten. */
struct jsdocsig_arg_t {
	std::string name;
	std::string type;        /* "" when untyped; "a|b" for a union */
	std::string deflt;       /* text after "=" ("" when none) */
	bool        optional = false;
	bool        placeholder = false;  /* deflt was written *word*: a description, not a value */
	bool        rest = false;         /* name... */
};

struct jsdocsig_usage_t {
	std::vector<std::vector<jsdocsig_arg_t> > forms;
};

/* NULL or "" parses as one empty form.  On failure returns false with err set. */
bool jsdocsig_parse(const char* usage, std::string& err, jsdocsig_usage_t& out);

/* The normalized text: "a, b", "[a] [,b]", forms joined with " or ". */
std::string jsdocsig_text(const jsdocsig_usage_t& u);

#endif /* BUILD_JSDOCS */

#endif /* JSDOCREG_H_ */
