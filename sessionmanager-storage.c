/* SPDX-License-Identifier: MIT */

#include "sessionmanager-storage.h"

#include "sessionmanager-i18n.h"
#include "sessionmanager-xml.h"

#include <glib/gstdio.h>

static gchar *
sessionmanager_storage_get_path (
	gboolean create_directory
)
{
	gchar *directory;
	gchar *path;

	directory = g_build_filename (
		g_get_user_data_dir (),
		"gedit",
		"plugins",
		"sessionmanager",
		NULL
	);

	/*
	 * ディレクトリの作成は保存時だけ行います。
	 * 読み込み時にまで作成すると、読み取り専用の場所でも
	 * 警告が出てしまいます。
	 */
	if (create_directory &&
	    g_mkdir_with_parents (directory, 0700) != 0)
	{
		g_warning (
			sessionmanager_translate (
				"sessionmanager: could not create the storage directory: %s",
				"sessionmanager: 保存先ディレクトリを作成できませんでした: %s"
			),
			directory
		);
	}

	path = g_build_filename (
		directory,
		"saved-sessions.xml",
		NULL
	);

	g_free (directory);

	return path;
}

static void
sessionmanager_storage_backup_broken_file (
	const gchar  *path,
	const GError *load_error
)
{
	GDateTime *now;
	gchar *timestamp;
	gchar *backup_path;

	now = g_date_time_new_now_local ();

	timestamp = g_date_time_format (
		now,
		"%Y%m%d-%H%M%S"
	);

	g_date_time_unref (now);

	backup_path = g_strdup_printf (
		"%s.broken-%s",
		path,
		timestamp
	);

	g_free (timestamp);

	if (g_rename (path, backup_path) == 0)
	{
		g_warning (
			sessionmanager_translate (
				"sessionmanager: the session file could not be read (%s); moved it to %s and starting with an empty store",
				"sessionmanager: セッションファイルを読み込めませんでした（%s）。%s へ退避して、空のストアで開始します"
			),
			load_error != NULL
				? load_error->message
				: "unknown error",
			backup_path
		);
	}
	else
	{
		g_warning (
			sessionmanager_translate (
				"sessionmanager: the session file could not be read (%s) and could not be moved aside",
				"sessionmanager: セッションファイルを読み込めませんでした（%s）。退避もできませんでした"
			),
			load_error != NULL
				? load_error->message
				: "unknown error"
		);
	}

	g_free (backup_path);
}

SessionmanagerSessionStore *
sessionmanager_storage_load (
	GError **error
)
{
	SessionmanagerSessionStore *store;
	gchar *path;

	path = sessionmanager_storage_get_path (FALSE);

	if (!g_file_test (path, G_FILE_TEST_EXISTS))
	{
		g_free (path);
		return NULL;
	}

	store = sessionmanager_xml_load (
		path,
		error
	);

	g_free (path);

	return store;
}

SessionmanagerSessionStore *
sessionmanager_storage_load_or_new (
	GError **error
)
{
	SessionmanagerSessionStore *store;
	GError *load_error = NULL;
	gchar *path;

	(void) error;

	path = sessionmanager_storage_get_path (FALSE);

	if (!g_file_test (path, G_FILE_TEST_EXISTS))
	{
		g_free (path);
		return sessionmanager_session_store_new ();
	}

	store = sessionmanager_xml_load (
		path,
		&load_error
	);

	if (store == NULL)
	{
		/*
		 * 壊れたファイルが残っていると、保存のたびに
		 * 読み込みが失敗して、すべてのセッション保存が
		 * 止まってしまいます。ファイルを退避して、
		 * 空のストアからやり直します。
		 */
		sessionmanager_storage_backup_broken_file (
			path,
			load_error
		);

		g_clear_error (&load_error);

		g_free (path);

		return sessionmanager_session_store_new ();
	}

	g_free (path);

	return store;
}

/*
 * 注意: 保存は「読み込み→変更→書き込み」の一連の処理で、
 * ロックは行いません。複数のgeditプロセスが同時に保存すると、
 * あとから書き込んだ方で上書きされ、先の変更が失われる
 * ことがあります（既知の制限）。
 */
gboolean
sessionmanager_storage_save (
	const SessionmanagerSessionStore *store,
	GError                        **error
)
{
	gboolean result;
	gchar *path;

	g_return_val_if_fail (store != NULL, FALSE);

	path = sessionmanager_storage_get_path (TRUE);

	result = sessionmanager_xml_save (
		store,
		path,
		error
	);

	g_free (path);

	return result;
}

SessionmanagerSession *
sessionmanager_storage_get_previous (
	SessionmanagerSessionStore *store
)
{
	g_return_val_if_fail (store != NULL, NULL);

	return sessionmanager_session_store_find (
		store,
		SESSIONMANAGER_PREVIOUS_SESSION_NAME
	);
}

void
sessionmanager_storage_replace_session (
	SessionmanagerSessionStore *store,
	SessionmanagerSession      *session
)
{
	g_return_if_fail (store != NULL);
	g_return_if_fail (session != NULL);

	sessionmanager_session_store_replace (
		store,
		session
	);
}
