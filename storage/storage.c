#define _POSIX_C_SOURCE 200809L

#include "storage/storage.h"
#include "sqlite3.h"

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#define SOKOBAN_MKDIR(path) _mkdir(path)
#else
#include <dirent.h>
#define SOKOBAN_MKDIR(path) mkdir((path), 0755)
#endif

static sqlite3 *g_db = NULL;

static char *str_dup(const char *s) {
    if (!s) {
        return NULL;
    }
    size_t len = strlen(s);
    char *copy = (char *)malloc(len + 1);
    if (copy) {
        memcpy(copy, s, len + 1);
    }
    return copy;
}

static bool is_existing_dir(const char *path) {
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static bool is_sep(char c) {
    return c == '/' || c == '\\';
}

/* mkdir that succeeds if the folder is already there (also covers drive
   roots like "C:" on Windows, which can't be created). */
static bool make_dir(const char *path) {
    return SOKOBAN_MKDIR(path) == 0 || errno == EEXIST || is_existing_dir(path);
}

static bool ensure_dir_recursive(const char *dir_path) {
    if (!dir_path || dir_path[0] == '\0') {
        return true;
    }
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", dir_path);
    size_t len = strlen(tmp);
    if (len > 1 && is_sep(tmp[len - 1])) {
        tmp[len - 1] = '\0';
    }
    for (char *p = tmp + 1; *p; p++) {
        if (is_sep(*p)) {
            char sep = *p;
            *p = '\0';
            if (!make_dir(tmp)) {
                return false;
            }
            *p = sep;
        }
    }
    return make_dir(tmp);
}

static void ensure_parent_dir(const char *file_path) {
    const char *slash = strrchr(file_path, '/');
    const char *bslash = strrchr(file_path, '\\');
    if (bslash && (!slash || bslash > slash)) {
        slash = bslash;
    }
    if (!slash) {
        return;
    }
    size_t dir_len = (size_t)(slash - file_path);
    if (dir_len == 0 || dir_len >= 512) {
        return;
    }
    char dir[512];
    memcpy(dir, file_path, dir_len);
    dir[dir_len] = '\0';
    ensure_dir_recursive(dir);
}

static bool column_exists(const char *table, const char *column) {
    char sql[128];
    snprintf(sql, sizeof(sql), "PRAGMA table_info(%s);", table);
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    bool found = false;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char *name = sqlite3_column_text(stmt, 1);
        if (name && strcmp((const char *)name, column) == 0) {
            found = true;
            break;
        }
    }
    sqlite3_finalize(stmt);
    return found;
}

static bool add_column_if_missing(const char *table, const char *column, const char *alter_sql) {
    if (column_exists(table, column)) {
        return true;
    }
    char *errmsg = NULL;
    if (sqlite3_exec(g_db, alter_sql, NULL, NULL, &errmsg) != SQLITE_OK) {
        fprintf(stderr, "[storage] migration failed (%s.%s): %s\n",
                table, column, errmsg ? errmsg : "unknown");
        sqlite3_free(errmsg);
        return false;
    }
    return true;
}

bool storage_init_db(const char *db_path) {
    if (!db_path || db_path[0] == '\0') {
        return false;
    }
    if (g_db) {
        storage_close_db();
    }

    ensure_parent_dir(db_path);

    if (sqlite3_open(db_path, &g_db) != SQLITE_OK) {
        fprintf(stderr, "[storage] sqlite3_open failed: %s\n",
                g_db ? sqlite3_errmsg(g_db) : "OOM");
        storage_close_db();
        return false;
    }

    const char *schema_sql =
        "PRAGMA foreign_keys = ON;"
        "CREATE TABLE IF NOT EXISTS Profile ("
        "    id         INTEGER PRIMARY KEY AUTOINCREMENT,"
        "    nom        TEXT NOT NULL,"
        "    prenom     TEXT NOT NULL,"
        "    created_at DATETIME DEFAULT CURRENT_TIMESTAMP,"
        "    character_id INTEGER NOT NULL DEFAULT 0,"
        "    UNIQUE(nom, prenom)"
        ");"
        "CREATE TABLE IF NOT EXISTS Saved ("
        "    profile_id     INTEGER PRIMARY KEY,"
        "    level_id       INTEGER NOT NULL,"
        "    grid_state     TEXT NOT NULL,"
        "    steps          INTEGER NOT NULL,"
        "    pushes         INTEGER NOT NULL,"
        "    elapsed_time   INTEGER NOT NULL,"
        "    undo_remaining INTEGER NOT NULL,"
        "    hint_remaining INTEGER NOT NULL,"
        "    moves          TEXT NOT NULL DEFAULT '',"
        "    FOREIGN KEY (profile_id) REFERENCES Profile(id)"
        ");"
        "CREATE TABLE IF NOT EXISTS Score ("
        "    profile_id   INTEGER NOT NULL,"
        "    level_id     INTEGER NOT NULL,"
        "    best_steps   INTEGER NOT NULL,"
        "    best_pushes  INTEGER NOT NULL,"
        "    best_time    INTEGER NOT NULL,"
        "    replay_moves TEXT NOT NULL,"
        "    PRIMARY KEY (profile_id, level_id),"
        "    FOREIGN KEY (profile_id) REFERENCES Profile(id)"
        ");";

    char *errmsg = NULL;
    if (sqlite3_exec(g_db, schema_sql, NULL, NULL, &errmsg) != SQLITE_OK) {
        fprintf(stderr, "[storage] schema init failed: %s\n", errmsg ? errmsg : "unknown");
        sqlite3_free(errmsg);
        storage_close_db();
        return false;
    }

    /* Upgrade databases created by older versions of the game. */
    if (!add_column_if_missing("Profile", "character_id",
                               "ALTER TABLE Profile ADD COLUMN character_id INTEGER NOT NULL DEFAULT 0;") ||
        !add_column_if_missing("Saved", "moves",
                               "ALTER TABLE Saved ADD COLUMN moves TEXT NOT NULL DEFAULT '';")) {
        storage_close_db();
        return false;
    }

    return true;
}

void storage_close_db(void) {
    if (g_db) {
        sqlite3_close(g_db);
        g_db = NULL;
    }
}

static void trim_copy(const char *src, char *dst, size_t dst_size) {
    if (!src || !dst || dst_size == 0) {
        return;
    }
    while (*src && isspace((unsigned char)*src)) {
        src++;
    }
    snprintf(dst, dst_size, "%s", src);
    size_t len = strlen(dst);
    while (len > 0 && isspace((unsigned char)dst[len - 1])) {
        dst[--len] = '\0';
    }
}

bool storage_load_or_create_profile(const char *nom, const char *prenom, Profile *out_profile) {
    if (!g_db || !nom || !prenom || !out_profile) {
        return false;
    }

    char clean_nom[64];
    char clean_prenom[64];
    trim_copy(nom, clean_nom, sizeof(clean_nom));
    trim_copy(prenom, clean_prenom, sizeof(clean_prenom));
    if (clean_nom[0] == '\0' || clean_prenom[0] == '\0') {
        return false;
    }

    memset(out_profile, 0, sizeof(Profile));

    const char *select_sql =
        "SELECT id, nom, prenom, COALESCE(created_at, ''), character_id "
        "FROM Profile WHERE nom = ? AND prenom = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, select_sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_text(stmt, 1, clean_nom, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, clean_prenom, -1, SQLITE_TRANSIENT);

    int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        out_profile->id = sqlite3_column_int(stmt, 0);
        const unsigned char *c_nom = sqlite3_column_text(stmt, 1);
        const unsigned char *c_prenom = sqlite3_column_text(stmt, 2);
        const unsigned char *c_date = sqlite3_column_text(stmt, 3);
        snprintf(out_profile->nom, sizeof(out_profile->nom), "%s", c_nom ? (const char *)c_nom : "");
        snprintf(out_profile->prenom, sizeof(out_profile->prenom), "%s", c_prenom ? (const char *)c_prenom : "");
        snprintf(out_profile->created_at, sizeof(out_profile->created_at), "%s", c_date ? (const char *)c_date : "");
        out_profile->character_id = sqlite3_column_int(stmt, 4);
        sqlite3_finalize(stmt);
        return true;
    }
    sqlite3_finalize(stmt);

    const char *insert_sql = "INSERT INTO Profile (nom, prenom) VALUES (?, ?);";
    if (sqlite3_prepare_v2(g_db, insert_sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_text(stmt, 1, clean_nom, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, clean_prenom, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        return false;
    }

    if (sqlite3_prepare_v2(g_db, select_sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_text(stmt, 1, clean_nom, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, clean_prenom, -1, SQLITE_TRANSIENT);
    bool ok = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        out_profile->id = sqlite3_column_int(stmt, 0);
        const unsigned char *c_nom = sqlite3_column_text(stmt, 1);
        const unsigned char *c_prenom = sqlite3_column_text(stmt, 2);
        const unsigned char *c_date = sqlite3_column_text(stmt, 3);
        snprintf(out_profile->nom, sizeof(out_profile->nom), "%s", c_nom ? (const char *)c_nom : "");
        snprintf(out_profile->prenom, sizeof(out_profile->prenom), "%s", c_prenom ? (const char *)c_prenom : "");
        snprintf(out_profile->created_at, sizeof(out_profile->created_at), "%s", c_date ? (const char *)c_date : "");
        out_profile->character_id = sqlite3_column_int(stmt, 4);
        ok = true;
    }
    sqlite3_finalize(stmt);
    return ok;
}

bool storage_get_profile(int profile_id, Profile *out_profile) {
    if (!g_db || profile_id <= 0 || !out_profile) {
        return false;
    }
    memset(out_profile, 0, sizeof(Profile));
    const char *sql =
        "SELECT id, nom, prenom, COALESCE(created_at, ''), character_id "
        "FROM Profile WHERE id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_int(stmt, 1, profile_id);
    bool ok = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char *c_nom = sqlite3_column_text(stmt, 1);
        const unsigned char *c_prenom = sqlite3_column_text(stmt, 2);
        const unsigned char *c_date = sqlite3_column_text(stmt, 3);
        out_profile->id = sqlite3_column_int(stmt, 0);
        snprintf(out_profile->nom, sizeof(out_profile->nom), "%s", c_nom ? (const char *)c_nom : "");
        snprintf(out_profile->prenom, sizeof(out_profile->prenom), "%s", c_prenom ? (const char *)c_prenom : "");
        snprintf(out_profile->created_at, sizeof(out_profile->created_at), "%s", c_date ? (const char *)c_date : "");
        out_profile->character_id = sqlite3_column_int(stmt, 4);
        ok = true;
    }
    sqlite3_finalize(stmt);
    return ok;
}

bool storage_rename_profile(int profile_id, const char *nom, const char *prenom) {
    if (!g_db || profile_id <= 0 || !nom || !prenom) {
        return false;
    }
    char clean_nom[64];
    char clean_prenom[64];
    trim_copy(nom, clean_nom, sizeof(clean_nom));
    trim_copy(prenom, clean_prenom, sizeof(clean_prenom));
    if (clean_nom[0] == '\0' || clean_prenom[0] == '\0') {
        return false;
    }
    const char *sql = "UPDATE Profile SET nom = ?, prenom = ? WHERE id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_text(stmt, 1, clean_nom, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, clean_prenom, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 3, profile_id);
    int rc = sqlite3_step(stmt); /* SQLITE_CONSTRAINT if the name is taken */
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE && sqlite3_changes(g_db) == 1;
}

bool storage_set_profile_character(int profile_id, int character_id) {
    if (!g_db || profile_id <= 0 || character_id < 0) {
        return false;
    }
    const char *sql = "UPDATE Profile SET character_id = ? WHERE id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_int(stmt, 1, character_id);
    sqlite3_bind_int(stmt, 2, profile_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

static bool exec_with_id(const char *sql, int id) {
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_int(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

bool storage_delete_profile(int profile_id) {
    if (!g_db || profile_id <= 0) {
        return false;
    }
    if (sqlite3_exec(g_db, "BEGIN;", NULL, NULL, NULL) != SQLITE_OK) {
        return false;
    }
    bool ok = exec_with_id("DELETE FROM Saved WHERE profile_id = ?;", profile_id) &&
              exec_with_id("DELETE FROM Score WHERE profile_id = ?;", profile_id) &&
              exec_with_id("DELETE FROM Profile WHERE id = ?;", profile_id) &&
              sqlite3_changes(g_db) == 1;
    sqlite3_exec(g_db, ok ? "COMMIT;" : "ROLLBACK;", NULL, NULL, NULL);
    return ok;
}

int storage_count_completed_levels(int profile_id) {
    if (!g_db || profile_id <= 0) {
        return 0;
    }
    const char *sql = "SELECT COUNT(*) FROM Score WHERE profile_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return 0;
    }
    sqlite3_bind_int(stmt, 1, profile_id);
    int n = (sqlite3_step(stmt) == SQLITE_ROW) ? sqlite3_column_int(stmt, 0) : 0;
    sqlite3_finalize(stmt);
    return n;
}

bool storage_save_game(const SavedGame *save) {
    if (!g_db || !save || save->profile_id <= 0 || !save->grid_state) {
        return false;
    }

    const char *sql =
        "INSERT INTO Saved "
        "(profile_id, level_id, grid_state, steps, pushes, elapsed_time, undo_remaining, hint_remaining, moves) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(profile_id) DO UPDATE SET "
        "level_id = excluded.level_id, "
        "grid_state = excluded.grid_state, "
        "steps = excluded.steps, "
        "pushes = excluded.pushes, "
        "elapsed_time = excluded.elapsed_time, "
        "undo_remaining = excluded.undo_remaining, "
        "hint_remaining = excluded.hint_remaining, "
        "moves = excluded.moves;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }

    sqlite3_bind_int(stmt, 1, save->profile_id);
    sqlite3_bind_int(stmt, 2, save->level_id);
    sqlite3_bind_text(stmt, 3, save->grid_state, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, save->steps);
    sqlite3_bind_int(stmt, 5, save->pushes);
    sqlite3_bind_int(stmt, 6, save->elapsed_time);
    sqlite3_bind_int(stmt, 7, save->undo_remaining);
    sqlite3_bind_int(stmt, 8, save->hint_remaining);
    sqlite3_bind_text(stmt, 9, save->moves ? save->moves : "", -1, SQLITE_TRANSIENT);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

bool storage_load_game(int profile_id, SavedGame *out_save) {
    if (!g_db || profile_id <= 0 || !out_save) {
        return false;
    }
    memset(out_save, 0, sizeof(SavedGame));

    const char *sql =
        "SELECT profile_id, level_id, grid_state, steps, pushes, elapsed_time, undo_remaining, hint_remaining, moves "
        "FROM Saved WHERE profile_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_int(stmt, 1, profile_id);

    bool found = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        out_save->profile_id = sqlite3_column_int(stmt, 0);
        out_save->level_id = sqlite3_column_int(stmt, 1);
        const unsigned char *gs = sqlite3_column_text(stmt, 2);
        out_save->grid_state = str_dup(gs ? (const char *)gs : "");
        out_save->steps = sqlite3_column_int(stmt, 3);
        out_save->pushes = sqlite3_column_int(stmt, 4);
        out_save->elapsed_time = sqlite3_column_int(stmt, 5);
        out_save->undo_remaining = sqlite3_column_int(stmt, 6);
        out_save->hint_remaining = sqlite3_column_int(stmt, 7);
        const unsigned char *mv = sqlite3_column_text(stmt, 8);
        out_save->moves = str_dup(mv ? (const char *)mv : "");
        found = (out_save->grid_state != NULL && out_save->moves != NULL);
    }
    sqlite3_finalize(stmt);
    return found;
}

void storage_free_saved_game(SavedGame *save) {
    if (!save) {
        return;
    }
    free(save->grid_state);
    save->grid_state = NULL;
    free(save->moves);
    save->moves = NULL;
}

bool storage_has_saved_game(int profile_id, int *out_level_id) {
    if (!g_db || profile_id <= 0) {
        return false;
    }
    const char *sql = "SELECT level_id FROM Saved WHERE profile_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_int(stmt, 1, profile_id);
    bool found = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        if (out_level_id) {
            *out_level_id = sqlite3_column_int(stmt, 0);
        }
        found = true;
    }
    sqlite3_finalize(stmt);
    return found;
}

bool storage_delete_saved_game(int profile_id) {
    if (!g_db || profile_id <= 0) {
        return false;
    }
    const char *sql = "DELETE FROM Saved WHERE profile_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_int(stmt, 1, profile_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

bool storage_update_score(int profile_id, int level_id,
                          int steps, int pushes, int elapsed_time,
                          const char *replay_moves, bool *out_new_record) {
    if (out_new_record) {
        *out_new_record = false;
    }
    if (!g_db || profile_id <= 0 || level_id <= 0) {
        return false;
    }
    const char *moves = replay_moves ? replay_moves : "";

    const char *check_sql =
        "SELECT best_steps, best_pushes, best_time "
        "FROM Score WHERE profile_id = ? AND level_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, check_sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_int(stmt, 1, profile_id);
    sqlite3_bind_int(stmt, 2, level_id);

    int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        int old_steps = sqlite3_column_int(stmt, 0);
        int old_pushes = sqlite3_column_int(stmt, 1);
        int old_time = sqlite3_column_int(stmt, 2);
        sqlite3_finalize(stmt);

        bool better = (steps < old_steps) ||
                      (steps == old_steps && elapsed_time < old_time) ||
                      (steps == old_steps && elapsed_time == old_time && pushes < old_pushes);
        if (!better) {
            return true;
        }

        const char *upd_sql =
            "UPDATE Score SET best_steps = ?, best_pushes = ?, best_time = ?, replay_moves = ? "
            "WHERE profile_id = ? AND level_id = ?;";
        if (sqlite3_prepare_v2(g_db, upd_sql, -1, &stmt, NULL) != SQLITE_OK) {
            return false;
        }
        sqlite3_bind_int(stmt, 1, steps);
        sqlite3_bind_int(stmt, 2, pushes);
        sqlite3_bind_int(stmt, 3, elapsed_time);
        sqlite3_bind_text(stmt, 4, moves, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 5, profile_id);
        sqlite3_bind_int(stmt, 6, level_id);
        rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        if (rc == SQLITE_DONE) {
            if (out_new_record) {
                *out_new_record = true;
            }
            return true;
        }
        return false;
    }
    sqlite3_finalize(stmt);

    const char *ins_sql =
        "INSERT INTO Score (profile_id, level_id, best_steps, best_pushes, best_time, replay_moves) "
        "VALUES (?, ?, ?, ?, ?, ?);";
    if (sqlite3_prepare_v2(g_db, ins_sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_int(stmt, 1, profile_id);
    sqlite3_bind_int(stmt, 2, level_id);
    sqlite3_bind_int(stmt, 3, steps);
    sqlite3_bind_int(stmt, 4, pushes);
    sqlite3_bind_int(stmt, 5, elapsed_time);
    sqlite3_bind_text(stmt, 6, moves, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc == SQLITE_DONE) {
        if (out_new_record) {
            *out_new_record = true;
        }
        return true;
    }
    return false;
}

bool storage_is_level_completed(int profile_id, int level_id) {
    if (!g_db || profile_id <= 0 || level_id <= 0) {
        return false;
    }
    const char *sql = "SELECT 1 FROM Score WHERE profile_id = ? AND level_id = ? LIMIT 1;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_int(stmt, 1, profile_id);
    sqlite3_bind_int(stmt, 2, level_id);
    bool completed = (sqlite3_step(stmt) == SQLITE_ROW);
    sqlite3_finalize(stmt);
    return completed;
}

bool storage_get_personal_best(int profile_id, int level_id, ScoreEntry *out_entry) {
    if (!g_db || profile_id <= 0 || level_id <= 0 || !out_entry) {
        return false;
    }
    memset(out_entry, 0, sizeof(ScoreEntry));

    const char *sql =
        "SELECT s.profile_id, s.level_id, p.nom, p.prenom, "
        "       s.best_steps, s.best_pushes, s.best_time, s.replay_moves "
        "FROM Score s JOIN Profile p ON p.id = s.profile_id "
        "WHERE s.profile_id = ? AND s.level_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_int(stmt, 1, profile_id);
    sqlite3_bind_int(stmt, 2, level_id);

    bool found = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        out_entry->profile_id = sqlite3_column_int(stmt, 0);
        out_entry->level_id = sqlite3_column_int(stmt, 1);
        const unsigned char *nom = sqlite3_column_text(stmt, 2);
        const unsigned char *prenom = sqlite3_column_text(stmt, 3);
        const unsigned char *rep = sqlite3_column_text(stmt, 7);
        snprintf(out_entry->nom, sizeof(out_entry->nom), "%s", nom ? (const char *)nom : "");
        snprintf(out_entry->prenom, sizeof(out_entry->prenom), "%s", prenom ? (const char *)prenom : "");
        out_entry->best_steps = sqlite3_column_int(stmt, 4);
        out_entry->best_pushes = sqlite3_column_int(stmt, 5);
        out_entry->best_time = sqlite3_column_int(stmt, 6);
        out_entry->replay_moves = str_dup(rep ? (const char *)rep : "");
        found = true;
    }
    sqlite3_finalize(stmt);
    return found;
}

int storage_get_top_scores(int level_id, ScoreEntry *out_entries, int max_entries) {
    if (!g_db || level_id <= 0 || !out_entries || max_entries <= 0) {
        return 0;
    }

    const char *sql =
        "SELECT s.profile_id, s.level_id, p.nom, p.prenom, "
        "       s.best_steps, s.best_pushes, s.best_time, s.replay_moves "
        "FROM Score s "
        "JOIN Profile p ON p.id = s.profile_id "
        "WHERE s.level_id = ? "
        "ORDER BY s.best_steps ASC, s.best_time ASC, s.best_pushes ASC "
        "LIMIT ?;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return 0;
    }
    sqlite3_bind_int(stmt, 1, level_id);
    sqlite3_bind_int(stmt, 2, max_entries);

    int count = 0;
    while (count < max_entries && sqlite3_step(stmt) == SQLITE_ROW) {
        ScoreEntry *e = &out_entries[count];
        memset(e, 0, sizeof(ScoreEntry));
        e->profile_id = sqlite3_column_int(stmt, 0);
        e->level_id = sqlite3_column_int(stmt, 1);
        const unsigned char *nom = sqlite3_column_text(stmt, 2);
        const unsigned char *prenom = sqlite3_column_text(stmt, 3);
        const unsigned char *rep = sqlite3_column_text(stmt, 7);
        snprintf(e->nom, sizeof(e->nom), "%s", nom ? (const char *)nom : "");
        snprintf(e->prenom, sizeof(e->prenom), "%s", prenom ? (const char *)prenom : "");
        e->best_steps = sqlite3_column_int(stmt, 4);
        e->best_pushes = sqlite3_column_int(stmt, 5);
        e->best_time = sqlite3_column_int(stmt, 6);
        e->replay_moves = str_dup(rep ? (const char *)rep : "");
        count++;
    }
    sqlite3_finalize(stmt);
    return count;
}

void storage_free_score_entries(ScoreEntry *entries, int count) {
    if (!entries) {
        return;
    }
    for (int i = 0; i < count; i++) {
        free(entries[i].replay_moves);
        entries[i].replay_moves = NULL;
    }
}

Grid *storage_load_level(const char *file_path) {
    if (!file_path) {
        return NULL;
    }
    FILE *fp = fopen(file_path, "rb");
    if (!fp) {
        return NULL;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long fsize = ftell(fp);
    if (fsize <= 0 || fsize > 1024 * 1024) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);

    char *buf = (char *)malloc((size_t)fsize + 1);
    if (!buf) {
        fclose(fp);
        return NULL;
    }
    size_t read_bytes = fread(buf, 1, (size_t)fsize, fp);
    fclose(fp);
    buf[read_bytes] = '\0';

    /* Strip trailing empty lines so grid dimensions stay tight */
    while (read_bytes > 0 && (buf[read_bytes - 1] == '\n' || buf[read_bytes - 1] == '\r')) {
        buf[--read_bytes] = '\0';
    }

    Grid *g = grid_deserialize(buf);
    free(buf);
    return g;
}

static uint32_t fnv1a_str(const char *s) {
    uint32_t h = 2166136261U;
    while (*s) {
        h ^= (uint8_t)(*s++);
        h *= 16777619U;
    }
    return h;
}

static bool ends_with_txt(const char *name) {
    size_t len = strlen(name);
    return len > 4 && strcmp(name + len - 4, ".txt") == 0;
}

static int compare_level_info(const void *a, const void *b) {
    const LevelInfo *la = (const LevelInfo *)a;
    const LevelInfo *lb = (const LevelInfo *)b;
    if (la->is_custom != lb->is_custom) {
        return la->is_custom ? 1 : -1;
    }
    if (!la->is_custom) {
        return la->level_id - lb->level_id;
    }
    return strcmp(la->path, lb->path);
}

static void parse_level_metadata(const char *filename, LevelInfo *info) {
    if (strncmp(filename, "level_", 6) == 0 && isdigit((unsigned char)filename[6])) {
        int num = atoi(filename + 6);
        info->is_custom = false;
        info->level_id = (num > 0) ? num : (int)(1000 + (fnv1a_str(filename) % 900000U));
        snprintf(info->name, sizeof(info->name), "Level %02d", num);
    } else {
        info->is_custom = true;
        info->level_id = (int)(1000 + (fnv1a_str(filename) % 900000U));
        char stem[128];
        snprintf(stem, sizeof(stem), "%.127s", filename);
        char *dot = strrchr(stem, '.');
        if (dot) {
            *dot = '\0';
        }
        for (char *p = stem; *p; p++) {
            if (*p == '_') {
                *p = ' ';
            }
        }
        snprintf(info->name, sizeof(info->name), "%s", stem);
    }
}

int storage_list_levels(const char *levels_dir, LevelInfo *out_levels, int max_levels) {
    if (!levels_dir || !out_levels || max_levels <= 0) {
        return 0;
    }

    int count = 0;
#ifdef _WIN32
    char pattern[600];
    snprintf(pattern, sizeof(pattern), "%s\\*.txt", levels_dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    do {
        if (count >= max_levels) {
            break;
        }
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            continue;
        }
        const char *fname = fd.cFileName;
#else
    DIR *dir = opendir(levels_dir);
    if (!dir) {
        return 0;
    }
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL && count < max_levels) {
        const char *fname = ent->d_name;
#endif
        if (fname[0] == '.' || !ends_with_txt(fname)) {
            continue;
        }

        LevelInfo *info = &out_levels[count];
        memset(info, 0, sizeof(LevelInfo));
        snprintf(info->path, sizeof(info->path), "%s/%s", levels_dir, fname);
        parse_level_metadata(fname, info);
        count++;
#ifdef _WIN32
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    }
    closedir(dir);
#endif

    if (count > 1) {
        qsort(out_levels, (size_t)count, sizeof(LevelInfo), compare_level_info);
    }
    return count;
}

bool storage_save_custom_level(const char *levels_dir, const Grid *grid,
                               const char *custom_name, char *out_path, int out_path_size) {
    if (!levels_dir || !grid) {
        return false;
    }
    if (!ensure_dir_recursive(levels_dir)) {
        return false;
    }

    char *serialized = grid_serialize(grid);
    if (!serialized) {
        return false;
    }

    char suffix[40] = "";
    if (custom_name && custom_name[0] != '\0') {
        size_t j = 0;
        for (size_t i = 0; custom_name[i] != '\0' && j + 1 < sizeof(suffix); i++) {
            unsigned char ch = (unsigned char)custom_name[i];
            if (isalnum(ch)) {
                suffix[j++] = (char)tolower(ch);
            } else if ((ch == ' ' || ch == '_' || ch == '-') && j > 0 && suffix[j - 1] != '_') {
                suffix[j++] = '_';
            }
        }
        while (j > 0 && suffix[j - 1] == '_') {
            j--;
        }
        suffix[j] = '\0';
    }

    char filepath[512];
    bool found_slot = false;
    for (int idx = 1; idx <= 99; idx++) {
        if (suffix[0] != '\0') {
            snprintf(filepath, sizeof(filepath), "%s/custom_%02d_%s.txt", levels_dir, idx, suffix);
        } else {
            snprintf(filepath, sizeof(filepath), "%s/custom_%02d.txt", levels_dir, idx);
        }

        FILE *check = fopen(filepath, "rb");
        if (!check) {
            /* Also ensure custom_XX prefix isn't already taken */
            char base_check[512];
            snprintf(base_check, sizeof(base_check), "%s/custom_%02d.txt", levels_dir, idx);
            FILE *check2 = fopen(base_check, "rb");
            if (!check2) {
                found_slot = true;
                break;
            }
            fclose(check2);
        } else {
            fclose(check);
        }
    }

    if (!found_slot) {
        free(serialized);
        return false;
    }

    FILE *fp = fopen(filepath, "wb");
    if (!fp) {
        free(serialized);
        return false;
    }
    fprintf(fp, "%s\n", serialized);
    fclose(fp);
    free(serialized);

    if (out_path && out_path_size > 0) {
        snprintf(out_path, (size_t)out_path_size, "%s", filepath);
    }
    return true;
}
