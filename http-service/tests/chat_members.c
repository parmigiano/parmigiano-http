#include "postgres/postgres_chats.h"
#include "logger.h"

#include <assert.h>

struct db
{
    const db_chat_member_t* members;
    size_t count;
    int calls;
    db_result_t result;
};

void logger_error(const char* fmt, ...)
{
    (void)fmt;
}

const char* db_error_message(db_t* db)
{
    (void)db;
    return "test error";
}

db_result_t execute_sql(db_t* db, const char* query, const char** params, int n_params)
{
    db->calls++;
    assert(strstr(query, "unnest($2::bigint[], $3::text[])"));
    assert(n_params == 3);
    assert(strcmp(params[0], "4294967297") == 0);

    const char* uids = params[1];
    const char* roles = params[2];
    assert(*uids == '{' && *roles == '{');
    uids++;
    roles++;

    for (size_t i = 0; i < db->count; i++)
    {
        if (i > 0)
        {
            assert(*uids == ',' && *roles == ',');
            uids++;
            roles++;
        }

        char* end = NULL;
        uint64_t uid = strtoull(uids, &end, 10);
        assert(end != uids && uid == db->members[i].user_uid);
        uids = end;

        const char* role = db->members[i].role;
        size_t length = strlen(role);
        assert(*roles == '"' && strncmp(roles + 1, role, length) == 0 && roles[length + 1] == '"');
        roles += length + 2;
    }

    assert(strcmp(uids, "}") == 0);
    assert(strcmp(roles, "}") == 0);
    return db->result;
}

static void check_members(db_chat_member_t* members, size_t count, db_result_t expected)
{
    db_t db = {.members = members, .count = count, .result = DB_OK};
    db_result_t result = db_chat_create_members(&db, UINT64_C(4294967297), members, count);

    assert(result == expected);
    assert(db.calls == (expected == DB_OK ? 1 : 0));
}

int main(void)
{
    db_chat_member_t members[] = {
        {.user_uid = 1, .role = "owner"},
        {.user_uid = 2, .role = "admin"},
        {.user_uid = 3, .role = "member"},
    };

    check_members(NULL, 0, DB_OK);
    check_members(members, 1, DB_OK);
    check_members(members, 3, DB_OK);
    check_members(NULL, 1, DB_ERROR);
    check_members(members, SIZE_MAX, DB_ERROR);

    db_t db = {.members = members, .count = 3, .result = DB_DUPLICATE};
    db_result_t result = db_chat_create_members(&db, UINT64_C(4294967297), members, 3);
    assert(result == DB_DUPLICATE && db.calls == 1);

    members[2].role = NULL;
    check_members(members, 3, DB_ERROR);
    members[2].role = "moderator";
    check_members(members, 3, DB_ERROR);
    members[2].role = "";
    check_members(members, 3, DB_ERROR);

    char long_role[5000];
    memset(long_role, 'x', sizeof(long_role) - 1);
    long_role[sizeof(long_role) - 1] = '\0';
    members[2].role = long_role;
    check_members(members, 3, DB_ERROR);

    /* Both serialized arrays exceed the former 4096-byte buffers. */
    size_t count = 1024;
    db_chat_member_t* large = calloc(count, sizeof(*large));
    assert(large);

    for (size_t i = 0; i < count; i++)
    {
        large[i].user_uid = INT64_MAX - i;
        large[i].role = "member";
    }

    check_members(large, count, DB_OK);
    free(large);

    return 0;
}
