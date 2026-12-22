/* Change main.ini and its password-protected identities together. */
#include "scfgsave.h"
#include "password_change_io.h"
#include "keyset_migration.h"

static int password_bytes(void *context, void *out, size_t capacity, size_t *len)
{
	const char *password = context;
	*len = strlen(password);
	if (!*len)
		return XP_CRYPTO_ERR_AUTHORIZATION;
	if (out) {
		if (capacity < *len)
			return XP_CRYPTO_ERR_BUFFER_TOO_SMALL;
		memcpy(out, password, *len);
	}
	return XP_CRYPTO_OK;
}

static int migrate_key_file(const char *ctrl, size_t index, const char *password)
{
	char active[MAX_PATH + 1], previous[MAX_PATH + 1];
	if (!password_path(active, ctrl, system_key_files[index].name)
	    || !password_path(previous, ctrl, system_key_files[index].previous))
		return XP_CRYPTO_ERR_IO;
	struct xp_keyset_config config = {
		.path = active, .mode = XP_KEYSET_CREATE,
		.format = system_key_files[index].pkcs8 ? XP_KEYSET_FORMAT_PKCS8_PEM : XP_KEYSET_FORMAT_MANIFEST,
		.password = password_bytes, .password_context = (void *)password,
	};
	int status = sbbs_migrate_keyset_if_missing(&config, previous, system_key_files[index].old_label,
	    system_key_files[index].new_label);
	/* The operator may delete a completed CSR while retaining its migration archive. */
	if (status == XP_CRYPTO_ERR_CONFLICT && strcmp(system_key_files[index].name, "csr.keys") == 0
	    && keyset_file_status(active) == XP_CRYPTO_ERR_NOT_FOUND
	    && keyset_file_status(previous) == XP_CRYPTO_ERR_NOT_FOUND)
		return XP_CRYPTO_OK;
	return status == XP_CRYPTO_ERR_NOT_FOUND ? XP_CRYPTO_OK : status;
}

static int stage_key(struct password_file *f, size_t index, const char *old_password, const char *new_password)
{
	int exists = password_file_exists(f->active);
	if (exists < 0 || !remove_if_present(f->candidate) || !remove_if_present(f->original))
		return XP_CRYPTO_ERR_IO;
	if (!exists)
		return XP_CRYPTO_ERR_NOT_FOUND;
	struct xp_keyset_config config = {
		.path = f->active, .mode = XP_KEYSET_READ_ONLY,
		.format = system_key_files[index].pkcs8 ? XP_KEYSET_FORMAT_PKCS8_PEM : XP_KEYSET_FORMAT_MANIFEST,
		.password = password_bytes, .password_context = (void *)old_password,
	};
	xp_keyset_t source = NULL;
	int status = xp_keyset_open(&source, &config);
	if (status == XP_CRYPTO_OK && !copy_key_file(f->active, f->original, false))
		status = XP_CRYPTO_ERR_IO;
	if (status == XP_CRYPTO_OK) {
		config.path = f->candidate;
		config.mode = XP_KEYSET_CREATE;
		config.password_context = (void *)new_password;
		status = xp_keyset_reencrypt_copy(source, &config, false);
	}
	xp_keyset_close(source);
	if (status == XP_CRYPTO_OK) {
		FILE *candidate = fopen(f->candidate, "r+b");
		bool ok = candidate && preserve_key_permissions(candidate, f->active);
		if (candidate && fclose(candidate) != 0)
			ok = false;
		if (!ok)
			status = XP_CRYPTO_ERR_IO;
	}
	/* Only a missing active file means there was nothing to change. */
	return status == XP_CRYPTO_ERR_NOT_FOUND ? XP_CRYPTO_ERR_CONFLICT : status;
}

static bool commit_record(const char *path, unsigned mask, str_list_t ini)
{
	char temp[MAX_PATH + 1];
	FILE *fp = xp_ca_open_private_temporary(path, temp, sizeof(temp));
	if (!fp)
		return false;
	bool ok = fprintf(fp, PASSWORD_CHANGE_RECORD "%u\n", mask) > 0
	    && strListWriteFile(fp, ini, "\n") == strListCount(ini) && !ferror(fp);
	if (!ok) {
		xp_ca_discard_private_temporary(fp, temp);
		return false;
	}
	return xp_ca_commit_private_temporary(fp, temp, path) == 0;
}

bool change_system_password(scfg_t *cfg, const char *old_password, char *error, size_t error_size)
{
	char path[MAX_PATH + 1], marker[MAX_PATH + 1], current[INI_MAX_VALUE_LEN];
	struct password_file files[SYSTEM_KEY_FILES] = {0};
	FILE *main = NULL;
	str_list_t ini = NULL;
	const char *where = "main.ini";
	int status = XP_CRYPTO_ERR_IO;
	bool locked = false, committed = false;
	if (cfg->prepped || !password_path(path, cfg->ctrl_dir, "main.ini") || !password_path(marker, path, ".rekey"))
		goto done;
	/* A first run may not have a main.ini yet. The normal configuration save
	 * creates it. Refuse to orphan a pre-existing installation's credentials. */
	if (password_file_exists(path) == 0) {
		char file[MAX_PATH + 1];
		if (password_file_exists(marker) != 0)
			goto done;
		for (size_t i = 0; i < SYSTEM_KEY_FILES; ++i) {
			char archive[MAX_PATH + 1];
			if (!password_path(file, cfg->ctrl_dir, system_key_files[i].name) || password_file_exists(file) != 0)
				goto done;
			if (!system_key_files[i].previous)
				continue;
			if (!password_path(file, cfg->ctrl_dir, system_key_files[i].previous) || password_file_exists(file) != 0
			    || !password_path(archive, file, ".cryptlib") || password_file_exists(archive) != 0)
				goto done;
		}
		if (write_main_cfg(cfg))
			return true;
		goto done;
	}
	main = fnopen(NULL, path, O_RDWR | O_BINARY);
	if (!main)
		goto done;
	int pending = password_file_exists(marker);
	if (pending < 0)
		goto done;
	if (pending) {
		committed = true;
		if (!lock_password_files(cfg->ctrl_dir, files) || !finish_password_change(main, marker, files))
			goto done;
		unlock_password_files(files);
		memset(files, 0, sizeof(files));
		committed = false;
	}
	rewind(main);
	ini = iniReadFile(main);
	if (!ini || ferror(main))
		goto done;
	iniGetString(ini, ROOT_SECTION, "password", "", current);
	if (pending && !strcmp(current, cfg->sys_pass)) {
		status = XP_CRYPTO_OK;
		goto done;
	}
	if (strcmp(current, old_password)) {
		status = XP_CRYPTO_ERR_CONFLICT;
		goto done;
	}
	for (size_t i = 0; i < SYSTEM_KEY_FILES; ++i) {
		where = system_key_files[i].previous;
		if (!where)
			continue;
		status = migrate_key_file(cfg->ctrl_dir, i, old_password);
		if (status != XP_CRYPTO_OK)
			goto done;
	}
	status = XP_CRYPTO_ERR_IO;
	where = "credential writer locks";
	if (!lock_password_files(cfg->ctrl_dir, files))
		goto done;
	locked = true;
	unsigned mask = 0;
	for (size_t i = 0; i < SYSTEM_KEY_FILES; ++i) {
		where = system_key_files[i].name;
		status = stage_key(&files[i], i, old_password, cfg->sys_pass);
		if (status == XP_CRYPTO_ERR_NOT_FOUND)
			continue;
		if (status != XP_CRYPTO_OK)
			goto done;
		mask |= 1U << i;
	}
	where = "main.ini.rekey";
	status = XP_CRYPTO_ERR_IO;
	iniFreeStringList(ini);
	ini = main_cfg_ini(cfg);
	if (!ini || !iniGetString(ini, ROOT_SECTION, "password", NULL, current) || strcmp(current, cfg->sys_pass))
		goto done;
	backup_main_ini(path, cfg->config_backup_level, main);
	if (!commit_record(marker, mask, ini))
		goto done;
	committed = true;
	where = "publishing credentials and main.ini";
	if (finish_password_change(main, marker, files))
		status = XP_CRYPTO_OK;
done:
	if (status != XP_CRYPTO_OK && error && error_size)
		snprintf(error, error_size, "%s: %s%s", where, xp_crypto_status_string(status),
		    committed ? ". The prepared change will resume on configuration load." : "");
	if (locked && !committed) {
		for (size_t i = 0; i < SYSTEM_KEY_FILES; ++i) {
			clean_key_candidate(&files[i]);
			(void)remove_if_present(files[i].original);
		}
	}
	unlock_password_files(files);
	iniFreeStringList(ini);
	xp_ca_scrub_memory(current, sizeof(current));
	if (main)
		fclose(main);
	return status == XP_CRYPTO_OK;
}
