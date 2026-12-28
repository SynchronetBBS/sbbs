/* Parser of the usages (argument lists) in the JavaScript documentation tables */

#include <string.h>
#include <string>
#include <vector>
#include "jsdocreg.h"

#ifdef BUILD_JSDOCS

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
