#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "opencloud/cluster.h"

#include <string.h>
#include <stdio.h>
#if !defined(_WIN32)
#include <sys/stat.h>
#include <unistd.h>
#else
#include <sys/stat.h>
#include <io.h>
#include <fcntl.h>
#include <stdlib.h>
#include <limits.h>
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <aclapi.h>
#endif

#if !defined(_WIN32)
static int posix_parent_directory_safe(const char *path)
{
    char parent[1024];
    const char *slash;
    size_t length;
    struct stat metadata;
    if (path == NULL || path[0] == '\0') return 0;
    slash = strrchr(path, '/');
    if (slash == NULL) {
        (void)strcpy(parent, ".");
    } else if (slash == path) {
        (void)strcpy(parent, "/");
    } else {
        length = (size_t)(slash - path);
        if (length >= sizeof(parent)) return 0;
        (void)memcpy(parent, path, length);
        parent[length] = '\0';
    }
    if (stat(parent, &metadata) != 0 || !S_ISDIR(metadata.st_mode))
        return 0;
    if ((metadata.st_mode & 0022U) != 0U &&
        (metadata.st_mode & 01000U) == 0U)
        return 0;
    return 1;
}
#endif

#if defined(_WIN32)
static int windows_current_user_sid(TOKEN_USER **user)
{
    HANDLE token = NULL;
    DWORD bytes = 0U;
    TOKEN_USER *value;
    if (user == NULL || !OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return 0;
    (void)GetTokenInformation(token, TokenUser, NULL, 0U, &bytes);
    if (bytes == 0U) { (void)CloseHandle(token); return 0; }
    value = (TOKEN_USER *)malloc((size_t)bytes);
    if (value == NULL) { (void)CloseHandle(token); return 0; }
    if (!GetTokenInformation(token, TokenUser, value, bytes, &bytes)) {
        free(value);
        (void)CloseHandle(token);
        return 0;
    }
    (void)CloseHandle(token);
    *user = value;
    return 1;
}

static int utf8_path_to_wide(const char *path, wchar_t *wide, size_t capacity)
{
    int length;
    if (path == NULL || wide == NULL || capacity == 0U || capacity > (size_t)INT_MAX)
        return 0;
    length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1,
        wide, (int)capacity);
    return length > 0;
}

static FILE *windows_create_private_file(const char *path)
{
    TOKEN_USER *user = NULL;
    BYTE system_sid[SECURITY_MAX_SID_SIZE];
    DWORD system_sid_size = sizeof(system_sid);
    DWORD acl_storage[64];
    PACL acl = (PACL)acl_storage;
    SECURITY_DESCRIPTOR descriptor;
    SECURITY_ATTRIBUTES attributes;
    HANDLE file = INVALID_HANDLE_VALUE;
    wchar_t wide_path[2048];
    int fd;
    FILE *stream;
    if (!utf8_path_to_wide(path, wide_path, sizeof(wide_path) / sizeof(wide_path[0])) ||
        !windows_current_user_sid(&user)) return NULL;
    if (!CreateWellKnownSid(WinLocalSystemSid, NULL, system_sid, &system_sid_size) ||
        !InitializeAcl(acl, sizeof(acl_storage), ACL_REVISION) ||
        !AddAccessAllowedAceEx(acl, ACL_REVISION, 0U, FILE_ALL_ACCESS, user->User.Sid) ||
        !AddAccessAllowedAceEx(acl, ACL_REVISION, 0U, FILE_ALL_ACCESS, system_sid) ||
        !InitializeSecurityDescriptor(&descriptor, SECURITY_DESCRIPTOR_REVISION) ||
        !SetSecurityDescriptorOwner(&descriptor, user->User.Sid, FALSE) ||
        !SetSecurityDescriptorDacl(&descriptor, TRUE, acl, FALSE) ||
        !SetSecurityDescriptorControl(&descriptor, SE_DACL_PROTECTED, SE_DACL_PROTECTED)) {
        free(user);
        return NULL;
    }
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = &descriptor;
    attributes.bInheritHandle = FALSE;
    file = CreateFileW(wide_path, GENERIC_WRITE, 0, &attributes, CREATE_NEW,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    free(user);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    fd = _open_osfhandle((intptr_t)file, _O_WRONLY | _O_TEXT);
    if (fd < 0) { (void)CloseHandle(file); return NULL; }
    stream = _fdopen(fd, "w");
    if (stream == NULL) { (void)_close(fd); return NULL; }
    return stream;
}

static int windows_validate_private_file(const char *path)
{
    TOKEN_USER *user = NULL;
    BYTE system_sid[SECURITY_MAX_SID_SIZE];
    DWORD system_sid_size = sizeof(system_sid);
    wchar_t wide_path[2048];
    HANDLE file = INVALID_HANDLE_VALUE;
    PSECURITY_DESCRIPTOR descriptor = NULL;
    PSID owner = NULL;
    PACL dacl = NULL;
    SECURITY_DESCRIPTOR_CONTROL control;
    DWORD revision = 0U;
    ACL_SIZE_INFORMATION acl_info;
    DWORD i;
    int found_user = 0;
    int found_system = 0;
    int valid = 0;
    FILE_ATTRIBUTE_TAG_INFO tag_info;
    if (!utf8_path_to_wide(path, wide_path, sizeof(wide_path) / sizeof(wide_path[0])) ||
        !windows_current_user_sid(&user) ||
        !CreateWellKnownSid(WinLocalSystemSid, NULL, system_sid, &system_sid_size))
        goto cleanup;
    file = CreateFileW(wide_path, READ_CONTROL | FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (file == INVALID_HANDLE_VALUE) goto cleanup;
    if (!GetFileInformationByHandleEx(file, FileAttributeTagInfo, &tag_info,
            sizeof(tag_info)) ||
        (tag_info.FileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) != 0U)
        goto cleanup;
    if (GetSecurityInfo(file, SE_FILE_OBJECT,
            OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
            &owner, NULL, &dacl, NULL, &descriptor) != ERROR_SUCCESS ||
        owner == NULL || !EqualSid(owner, user->User.Sid) || dacl == NULL)
        goto cleanup;
    if (!GetSecurityDescriptorControl(descriptor, &control, &revision) ||
        (control & SE_DACL_PROTECTED) == 0U ||
        !GetAclInformation(dacl, &acl_info, sizeof(acl_info), AclSizeInformation))
        goto cleanup;
    for (i = 0U; i < acl_info.AceCount; ++i) {
        void *ace = NULL;
        ACCESS_ALLOWED_ACE *allowed;
        PSID ace_sid;
        if (!GetAce(dacl, i, &ace) || ace == NULL ||
            *(BYTE *)ace != ACCESS_ALLOWED_ACE_TYPE) goto cleanup;
        allowed = (ACCESS_ALLOWED_ACE *)ace;
        ace_sid = (PSID)&allowed->SidStart;
        if (allowed->Header.AceFlags != 0U || allowed->Mask != FILE_ALL_ACCESS)
            goto cleanup;
        if (EqualSid(ace_sid, user->User.Sid)) {
            if (found_user != 0) goto cleanup;
            found_user = 1;
        } else if (EqualSid(ace_sid, system_sid)) {
            if (found_system != 0) goto cleanup;
            found_system = 1;
        } else goto cleanup;
    }
    valid = found_user && found_system;
cleanup:
    if (descriptor != NULL) (void)LocalFree(descriptor);
    if (file != INVALID_HANDLE_VALUE) (void)CloseHandle(file);
    free(user);
    return valid;
}

static FILE *windows_open_read_file(const char *path)
{
    wchar_t wide_path[2048];
    if (!utf8_path_to_wide(path, wide_path, sizeof(wide_path) / sizeof(wide_path[0])))
        return NULL;
    return _wfopen(wide_path, L"r");
}

static int replace_file_atomically(const char *temporary, const char *destination)
{
    wchar_t wide_temporary[2048];
    wchar_t wide_destination[2048];
    int temporary_length;
    int destination_length;
    temporary_length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        temporary, -1, wide_temporary, (int)(sizeof(wide_temporary) / sizeof(wide_temporary[0])));
    destination_length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        destination, -1, wide_destination, (int)(sizeof(wide_destination) / sizeof(wide_destination[0])));
    if (temporary_length <= 0 || destination_length <= 0) return 0;
    return MoveFileExW(wide_temporary, wide_destination,
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}
#else
static int replace_file_atomically(const char *temporary, const char *destination)
{
    return rename(temporary, destination) == 0;
}
#endif

static int copy_identity_field(char *destination, size_t capacity, const char *source)
{
    size_t length;
    if (source == NULL) return 0;
    length = strlen(source);
    if (length == 0U || length >= capacity) return 0;
    (void)memset(destination, 0, capacity);
    (void)memcpy(destination, source, length);
    return 1;
}

static int valid_message_type(uint16_t type)
{
    return type == OPENCLOUD_MESSAGE_CLUSTER_JOIN ||
           type == OPENCLOUD_MESSAGE_CLUSTER_HEARTBEAT ||
           type == OPENCLOUD_MESSAGE_CLUSTER_LEAVE;
}

static void inventory_put_u32(unsigned char *out, uint32_t value)
{
    out[0] = (unsigned char)(value >> 24);
    out[1] = (unsigned char)(value >> 16);
    out[2] = (unsigned char)(value >> 8);
    out[3] = (unsigned char)value;
}

static uint32_t inventory_get_u32(const unsigned char *in)
{
    return ((uint32_t)in[0] << 24) | ((uint32_t)in[1] << 16) |
           ((uint32_t)in[2] << 8) | (uint32_t)in[3];
}

static void inventory_put_u64(unsigned char *out, uint64_t value)
{
    unsigned int i;
    for (i = 0U; i < 8U; ++i)
        out[i] = (unsigned char)(value >> (56U - (i * 8U)));
}

static uint64_t inventory_get_u64(const unsigned char *in)
{
    uint64_t value = 0U;
    unsigned int i;
    for (i = 0U; i < 8U; ++i) value = (value << 8) | (uint64_t)in[i];
    return value;
}


static int valid_fingerprint(const char *value)
{
    size_t i;
    if (value == NULL || strlen(value) != 95U) return 0;
    for (i = 0U; i < 95U; ++i) {
        if ((i % 3U) == 2U) {
            if (value[i] != ':') return 0;
        } else if (!((value[i] >= '0' && value[i] <= '9') ||
                     (value[i] >= 'A' && value[i] <= 'F'))) return 0;
    }
    return 1;
}

static int valid_node_id(const char *value)
{
    size_t i;
    if (value == NULL || value[0] == '\0' ||
        strlen(value) >= OPENCLOUD_CLUSTER_NODE_ID_SIZE) return 0;
    for (i = 0U; value[i] != '\0'; ++i) {
        const unsigned char c = (unsigned char)value[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.'))
            return 0;
    }
    return 1;
}

static const char *cluster_role_name(opencloud_cluster_role role)
{
    switch (role) {
    case OPENCLOUD_CLUSTER_ROLE_WORKER: return "worker";
    case OPENCLOUD_CLUSTER_ROLE_OBSERVER: return "observer";
    case OPENCLOUD_CLUSTER_ROLE_OPERATOR: return "operator";
    default: return NULL;
    }
}

static int cluster_role_parse(const char *name, opencloud_cluster_role *role)
{
    if (name == NULL || role == NULL) return 0;
    if (strcmp(name, "worker") == 0) *role = OPENCLOUD_CLUSTER_ROLE_WORKER;
    else if (strcmp(name, "observer") == 0) *role = OPENCLOUD_CLUSTER_ROLE_OBSERVER;
    else if (strcmp(name, "operator") == 0) *role = OPENCLOUD_CLUSTER_ROLE_OPERATOR;
    else return 0;
    return 1;
}

opencloud_cluster_result opencloud_cluster_trust_save(
    const char *path, const opencloud_cluster *cluster)
{
    char temporary[1024];
    FILE *file;
    size_t i;
    int failed = 0;
    int path_length;
    if (path == NULL || path[0] == '\0' || cluster == NULL ||
        cluster->peer_count > OPENCLOUD_CLUSTER_MAX_PEERS)
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
#if !defined(_WIN32)
    if (!posix_parent_directory_safe(path)) return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
#endif
    path_length = snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    if (path_length <= 0 || (size_t)path_length >= sizeof(temporary))
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
#if defined(_WIN32)
    file = windows_create_private_file(temporary);
#else
    file = fopen(temporary, "wx");
#endif
    if (file == NULL) return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
#if !defined(_WIN32)
    if (fchmod(fileno(file), 0600) != 0) failed = 1;
#else
    /* Windows ACLs are applied atomically when the temporary file is created. */
#endif
    if (!failed && fprintf(file, "OCLDTRUST2\n") < 0) failed = 1;
    for (i = 0U; !failed && i < cluster->peer_count; ++i) {
        const opencloud_cluster_peer *peer = &cluster->peers[i];
        const char *role = cluster_role_name(peer->role);
        if (!valid_node_id(peer->node_id) || !valid_fingerprint(peer->fingerprint) ||
            role == NULL ||
            fprintf(file, "%s=%s|%s\n", peer->node_id, peer->fingerprint, role) < 0)
            failed = 1;
    }
    if (fflush(file) != 0) failed = 1;
    if (fclose(file) != 0) failed = 1;
    if (failed) {
        (void)remove(temporary);
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    }
    if (!replace_file_atomically(temporary, path)) {
        (void)remove(temporary);
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    }
    return OPENCLOUD_CLUSTER_OK;
}

opencloud_cluster_result opencloud_cluster_trust_load(
    const char *path, opencloud_cluster *cluster)
{
    FILE *file;
    char line[OPENCLOUD_CLUSTER_NODE_ID_SIZE + OPENCLOUD_CLUSTER_FINGERPRINT_SIZE + 32U];
    opencloud_cluster loaded;
    int first_line = 1;
    int version_two = 0;
    if (path == NULL || path[0] == '\0' || cluster == NULL)
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
#if !defined(_WIN32)
    if (!posix_parent_directory_safe(path))
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
#endif
#if !defined(_WIN32)
    {
        struct stat metadata;
        if (lstat(path, &metadata) != 0 || !S_ISREG(metadata.st_mode) ||
            metadata.st_uid != geteuid() || (metadata.st_mode & 077U) != 0U)
            return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    }
#else
    if (!windows_validate_private_file(path))
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
#endif
#if defined(_WIN32)
    file = windows_open_read_file(path);
#else
    file = fopen(path, "r");
#endif
    if (file == NULL) return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    opencloud_cluster_init(&loaded);
    while (fgets(line, (int)sizeof(line), file) != NULL) {
        char *newline = strchr(line, '\n');
        char *separator;
        char *role_separator;
        opencloud_cluster_role role = OPENCLOUD_CLUSTER_ROLE_WORKER;
        if (newline == NULL) {
            (void)fclose(file);
            return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
        }
        *newline = '\0';
        if (newline > line && newline[-1] == '\r') newline[-1] = '\0';
        if (first_line != 0) {
            first_line = 0;
            if (strcmp(line, "OCLDTRUST2") == 0) {
                version_two = 1;
                continue;
            }
        }
        separator = strchr(line, '=');
        if (separator == NULL || strchr(separator + 1, '=') != NULL) {
            (void)fclose(file);
            return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
        }
        *separator = '\0';
        role_separator = strchr(separator + 1, '|');
        if (version_two != 0) {
            if (role_separator == NULL || strchr(role_separator + 1, '|') != NULL) {
                (void)fclose(file);
                return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
            }
            *role_separator = '\0';
            if (!cluster_role_parse(role_separator + 1, &role)) {
                (void)fclose(file);
                return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
            }
        } else if (role_separator != NULL) {
            (void)fclose(file);
            return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
        }
        if (!valid_node_id(line) || !valid_fingerprint(separator + 1) ||
            opencloud_cluster_find(&loaded, line) != NULL ||
            opencloud_cluster_approve_peer(&loaded, line, separator + 1) !=
                OPENCLOUD_CLUSTER_OK ||
            opencloud_cluster_set_peer_role(&loaded, line, role) !=
                OPENCLOUD_CLUSTER_OK) {
            (void)fclose(file);
            return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
        }
    }
    if (ferror(file) != 0) {
        (void)fclose(file);
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    }
    (void)fclose(file);
    *cluster = loaded;
    return OPENCLOUD_CLUSTER_OK;
}


static int snapshot_field_valid(const char *value, size_t capacity)
{
    return value != NULL && value[0] != '\0' &&
        memchr(value, '\0', capacity) != NULL &&
        strchr(value, '|') == NULL && strchr(value, '\n') == NULL &&
        strchr(value, '\r') == NULL;
}

opencloud_cluster_result opencloud_cluster_snapshot_save(
    const char *path, const opencloud_cluster *cluster)
{
    char temporary[1024];
    FILE *file;
    size_t i;
    int failed = 0;
    int length;
    if (path == NULL || path[0] == '\0' || cluster == NULL ||
        cluster->peer_count > OPENCLOUD_CLUSTER_MAX_PEERS)
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
#if !defined(_WIN32)
    if (!posix_parent_directory_safe(path)) return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
#endif
    length = snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    if (length <= 0 || (size_t)length >= sizeof(temporary))
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
#if defined(_WIN32)
    file = windows_create_private_file(temporary);
#else
    file = fopen(temporary, "wx");
#endif
    if (file == NULL) return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
#if !defined(_WIN32)
    if (fchmod(fileno(file), 0600) != 0) failed = 1;
#else
    /* Windows ACLs are applied atomically when the temporary file is created. */
#endif
    for (i = 0U; !failed && i < cluster->peer_count; ++i) {
        const opencloud_cluster_peer *peer = &cluster->peers[i];
        if (peer->operating_system[0] == '\0') continue;
        if (!valid_node_id(peer->node_id) || !valid_fingerprint(peer->fingerprint) ||
            !snapshot_field_valid(peer->operating_system, sizeof(peer->operating_system)) ||
            !snapshot_field_valid(peer->architecture, sizeof(peer->architecture)) ||
            fprintf(file, "%s|%s|%s|%s|%u|%llu\n", peer->node_id,
                peer->fingerprint, peer->operating_system, peer->architecture,
                (unsigned int)peer->logical_cpu_count,
                (unsigned long long)peer->memory_bytes) < 0)
            failed = 1;
    }
    if (fflush(file) != 0) failed = 1;
    if (fclose(file) != 0) failed = 1;
    if (failed) {
        (void)remove(temporary);
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    }
    if (!replace_file_atomically(temporary, path)) {
        (void)remove(temporary);
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    }
    return OPENCLOUD_CLUSTER_OK;
}

opencloud_cluster_result opencloud_cluster_snapshot_load(
    const char *path, opencloud_cluster *cluster)
{
    FILE *file;
    char line[512];
    opencloud_cluster loaded;
    char seen_node_ids[OPENCLOUD_CLUSTER_MAX_PEERS][OPENCLOUD_CLUSTER_NODE_ID_SIZE];
    size_t seen_count = 0U;
    if (path == NULL || path[0] == '\0' || cluster == NULL)
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
#if !defined(_WIN32)
    if (!posix_parent_directory_safe(path))
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
#endif
#if !defined(_WIN32)
    {
        struct stat metadata;
        if (lstat(path, &metadata) != 0 || !S_ISREG(metadata.st_mode) ||
            metadata.st_uid != geteuid() || (metadata.st_mode & 077U) != 0U)
            return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    }
#else
    if (!windows_validate_private_file(path))
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
#endif
#if defined(_WIN32)
    file = windows_open_read_file(path);
#else
    file = fopen(path, "r");
#endif
    if (file == NULL) return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    loaded = *cluster;
    while (fgets(line, (int)sizeof(line), file) != NULL) {
        char node_id[OPENCLOUD_CLUSTER_NODE_ID_SIZE];
        char fingerprint[OPENCLOUD_CLUSTER_FINGERPRINT_SIZE];
        char os[64];
        char arch[64];
        unsigned int cpus;
        unsigned long long memory;
        char extra;
        char *newline = strchr(line, '\n');
        opencloud_cluster_peer *peer = NULL;
        size_t i;
        if (newline == NULL) { (void)fclose(file); return OPENCLOUD_CLUSTER_ERROR_PROTOCOL; }
        *newline = '\0';
        if (newline > line && newline[-1] == '\r') newline[-1] = '\0';
        if (sscanf(line, "%63[^|]|%95[^|]|%63[^|]|%63[^|]|%u|%llu%c",
                node_id, fingerprint, os, arch, &cpus, &memory, &extra) != 6 ||
            !valid_node_id(node_id) || !valid_fingerprint(fingerprint) ||
            os[0] == '\0' || arch[0] == '\0') {
            (void)fclose(file); return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
        }
        if (seen_count >= OPENCLOUD_CLUSTER_MAX_PEERS) {
            (void)fclose(file); return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
        }
        {
            size_t seen_index;
            for (seen_index = 0U; seen_index < seen_count; ++seen_index) {
                if (strcmp(seen_node_ids[seen_index], node_id) == 0) {
                    (void)fclose(file); return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
                }
            }
            (void)snprintf(seen_node_ids[seen_count],
                sizeof(seen_node_ids[seen_count]), "%s", node_id);
            ++seen_count;
        }
        for (i = 0U; i < loaded.peer_count; ++i) {
            if (strcmp(loaded.peers[i].node_id, node_id) == 0) {
                peer = &loaded.peers[i]; break;
            }
        }
        if (peer == NULL || strcmp(peer->fingerprint, fingerprint) != 0) {
            (void)fclose(file); return OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH;
        }
        (void)snprintf(peer->operating_system, sizeof(peer->operating_system), "%s", os);
        (void)snprintf(peer->architecture, sizeof(peer->architecture), "%s", arch);
        peer->logical_cpu_count = (uint32_t)cpus;
        peer->memory_bytes = (uint64_t)memory;
    }
    if (ferror(file) != 0) { (void)fclose(file); return OPENCLOUD_CLUSTER_ERROR_PROTOCOL; }
    (void)fclose(file);
    *cluster = loaded;
    return OPENCLOUD_CLUSTER_OK;
}

void opencloud_cluster_init(opencloud_cluster *cluster)
{
    if (cluster != NULL) (void)memset(cluster, 0, sizeof(*cluster));
}

const opencloud_cluster_peer *opencloud_cluster_find(
    const opencloud_cluster *cluster, const char *node_id)
{
    size_t i;
    if (cluster == NULL || node_id == NULL) return NULL;
    for (i = 0U; i < cluster->peer_count; ++i) {
        if (strcmp(cluster->peers[i].node_id, node_id) == 0)
            return &cluster->peers[i];
    }
    return NULL;
}

opencloud_cluster_result opencloud_cluster_approve_peer(
    opencloud_cluster *cluster, const char *node_id, const char *fingerprint)
{
    size_t i;
    opencloud_cluster_peer *peer = NULL;
    if (cluster == NULL || node_id == NULL || fingerprint == NULL ||
        !valid_node_id(node_id) || !valid_fingerprint(fingerprint))
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    for (i = 0U; i < cluster->peer_count; ++i) {
        if (strcmp(cluster->peers[i].node_id, node_id) == 0) {
            peer = &cluster->peers[i];
            break;
        }
        if (strcmp(cluster->peers[i].fingerprint, fingerprint) == 0)
            return OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH;
    }
    if (peer != NULL) {
        if (strcmp(peer->fingerprint, fingerprint) != 0)
            return OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH;
        return OPENCLOUD_CLUSTER_OK;
    }
    if (cluster->peer_count >= OPENCLOUD_CLUSTER_MAX_PEERS)
        return OPENCLOUD_CLUSTER_ERROR_CAPACITY;
    peer = &cluster->peers[cluster->peer_count++];
    (void)memset(peer, 0, sizeof(*peer));
    if (!copy_identity_field(peer->node_id, sizeof(peer->node_id), node_id) ||
        !copy_identity_field(peer->fingerprint, sizeof(peer->fingerprint), fingerprint)) {
        (void)memset(peer, 0, sizeof(*peer));
        --cluster->peer_count;
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    }
    peer->state = OPENCLOUD_CLUSTER_PEER_APPROVED;
    peer->role = OPENCLOUD_CLUSTER_ROLE_WORKER;
    return OPENCLOUD_CLUSTER_OK;
}

opencloud_cluster_result opencloud_cluster_set_peer_role(
    opencloud_cluster *cluster, const char *node_id, opencloud_cluster_role role)
{
    size_t i;
    if (cluster == NULL || node_id == NULL ||
        memchr(node_id, '\0', OPENCLOUD_CLUSTER_NODE_ID_SIZE) == NULL ||
        (role != OPENCLOUD_CLUSTER_ROLE_WORKER &&
         role != OPENCLOUD_CLUSTER_ROLE_OBSERVER &&
         role != OPENCLOUD_CLUSTER_ROLE_OPERATOR))
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    for (i = 0U; i < cluster->peer_count; ++i) {
        if (strcmp(cluster->peers[i].node_id, node_id) == 0) {
            cluster->peers[i].role = role;
            return OPENCLOUD_CLUSTER_OK;
        }
    }
    return OPENCLOUD_CLUSTER_ERROR_NOT_APPROVED;
}

opencloud_cluster_result opencloud_cluster_authorize_message(
    const opencloud_cluster *cluster, const char *node_id, const char *fingerprint,
    uint16_t message_type)
{
    const opencloud_cluster_peer *peer;
    if (cluster == NULL || node_id == NULL || fingerprint == NULL ||
        memchr(node_id, '\0', OPENCLOUD_CLUSTER_NODE_ID_SIZE) == NULL ||
        memchr(fingerprint, '\0', OPENCLOUD_CLUSTER_FINGERPRINT_SIZE) == NULL)
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    peer = opencloud_cluster_find(cluster, node_id);
    if (peer == NULL) return OPENCLOUD_CLUSTER_ERROR_NOT_APPROVED;
    if (strcmp(peer->fingerprint, fingerprint) != 0)
        return OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH;
    if (peer->role != OPENCLOUD_CLUSTER_ROLE_WORKER ||
        (message_type != OPENCLOUD_MESSAGE_CLUSTER_JOIN &&
         message_type != OPENCLOUD_MESSAGE_CLUSTER_HEARTBEAT &&
         message_type != OPENCLOUD_MESSAGE_CLUSTER_LEAVE &&
         message_type != OPENCLOUD_MESSAGE_CLUSTER_INVENTORY))
        return OPENCLOUD_CLUSTER_ERROR_UNAUTHORIZED;
    return OPENCLOUD_CLUSTER_OK;
}

opencloud_cluster_result opencloud_cluster_apply(
    opencloud_cluster *cluster, const opencloud_cluster_event *event,
    const char *authenticated_peer_fingerprint, uint64_t now_seconds)
{
    size_t i;
    opencloud_cluster_peer *peer = NULL;
    if (cluster == NULL || event == NULL || authenticated_peer_fingerprint == NULL ||
        memchr(authenticated_peer_fingerprint, '\0', OPENCLOUD_CLUSTER_FINGERPRINT_SIZE) == NULL ||
        !valid_message_type(event->message_type) ||
        memchr(event->node_id, '\0', sizeof(event->node_id)) == NULL ||
        memchr(event->fingerprint, '\0', sizeof(event->fingerprint)) == NULL ||
        event->node_id[0] == '\0' || event->fingerprint[0] == '\0')
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    for (i = 0U; i < cluster->peer_count; ++i) {
        if (strcmp(cluster->peers[i].node_id, event->node_id) == 0) {
            peer = &cluster->peers[i];
            break;
        }
    }
    if (peer == NULL) return OPENCLOUD_CLUSTER_ERROR_NOT_APPROVED;
    if (strcmp(peer->fingerprint, event->fingerprint) != 0 ||
        strcmp(event->fingerprint, authenticated_peer_fingerprint) != 0)
        return OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH;
    if (opencloud_cluster_authorize_message(cluster, event->node_id,
            authenticated_peer_fingerprint, event->message_type) != OPENCLOUD_CLUSTER_OK)
        return OPENCLOUD_CLUSTER_ERROR_UNAUTHORIZED;
    if (event->message_type == OPENCLOUD_MESSAGE_CLUSTER_JOIN) {
        peer->state = OPENCLOUD_CLUSTER_PEER_ONLINE;
        peer->last_seen_seconds = now_seconds;
        return OPENCLOUD_CLUSTER_OK;
    }
    if (peer->state != OPENCLOUD_CLUSTER_PEER_ONLINE &&
        peer->state != OPENCLOUD_CLUSTER_PEER_STALE)
        return OPENCLOUD_CLUSTER_ERROR_NOT_MEMBER;
    if (event->message_type == OPENCLOUD_MESSAGE_CLUSTER_HEARTBEAT) {
        peer->state = OPENCLOUD_CLUSTER_PEER_ONLINE;
        peer->last_seen_seconds = now_seconds;
    } else {
        peer->state = OPENCLOUD_CLUSTER_PEER_OFFLINE;
        peer->last_seen_seconds = now_seconds;
    }
    return OPENCLOUD_CLUSTER_OK;
}

void opencloud_cluster_expire(opencloud_cluster *cluster, uint64_t now_seconds,
                              uint64_t heartbeat_timeout_seconds)
{
    size_t i;
    if (cluster == NULL || heartbeat_timeout_seconds == 0U) return;
    for (i = 0U; i < cluster->peer_count; ++i) {
        opencloud_cluster_peer *peer = &cluster->peers[i];
        if (peer->state == OPENCLOUD_CLUSTER_PEER_ONLINE &&
            now_seconds >= peer->last_seen_seconds &&
            now_seconds - peer->last_seen_seconds > heartbeat_timeout_seconds)
            peer->state = OPENCLOUD_CLUSTER_PEER_STALE;
    }
}

opencloud_cluster_result opencloud_cluster_event_encode(
    const opencloud_cluster_event *event, unsigned char *output, size_t output_size)
{
    if (event == NULL || output == NULL || output_size < OPENCLOUD_CLUSTER_PEER_PAYLOAD_SIZE ||
        !valid_message_type(event->message_type) || event->node_id[0] == '\0' ||
        event->fingerprint[0] == '\0' ||
        memchr(event->node_id, '\0', sizeof(event->node_id)) == NULL ||
        memchr(event->fingerprint, '\0', sizeof(event->fingerprint)) == NULL)
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    (void)memset(output, 0, OPENCLOUD_CLUSTER_PEER_PAYLOAD_SIZE);
    (void)memcpy(output, event->node_id, strlen(event->node_id));
    (void)memcpy(output + OPENCLOUD_CLUSTER_NODE_ID_SIZE,
                 event->fingerprint, strlen(event->fingerprint));
    return OPENCLOUD_CLUSTER_OK;
}

opencloud_cluster_result opencloud_cluster_event_decode(
    uint16_t message_type, const unsigned char *payload, size_t payload_length,
    opencloud_cluster_event *event)
{
    if (!valid_message_type(message_type) || payload == NULL || event == NULL ||
        payload_length != OPENCLOUD_CLUSTER_PEER_PAYLOAD_SIZE)
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    if (memchr(payload, '\0', OPENCLOUD_CLUSTER_NODE_ID_SIZE) == NULL ||
        memchr(payload + OPENCLOUD_CLUSTER_NODE_ID_SIZE, '\0',
               OPENCLOUD_CLUSTER_FINGERPRINT_SIZE) == NULL)
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    (void)memset(event, 0, sizeof(*event));
    event->message_type = message_type;
    (void)memcpy(event->node_id, payload, OPENCLOUD_CLUSTER_NODE_ID_SIZE);
    (void)memcpy(event->fingerprint, payload + OPENCLOUD_CLUSTER_NODE_ID_SIZE,
                 OPENCLOUD_CLUSTER_FINGERPRINT_SIZE);
    if (event->node_id[0] == '\0' || event->fingerprint[0] == '\0')
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    return OPENCLOUD_CLUSTER_OK;
}


opencloud_cluster_result opencloud_cluster_inventory_encode(
    const opencloud_cluster_inventory *inventory, unsigned char *output,
    size_t output_size)
{
    if (inventory == NULL || output == NULL ||
        output_size < OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE ||
        memchr(inventory->node_id, '\0', sizeof(inventory->node_id)) == NULL ||
        memchr(inventory->fingerprint, '\0', sizeof(inventory->fingerprint)) == NULL ||
        memchr(inventory->operating_system, '\0', sizeof(inventory->operating_system)) == NULL ||
        memchr(inventory->architecture, '\0', sizeof(inventory->architecture)) == NULL ||
        !valid_node_id(inventory->node_id) || !valid_fingerprint(inventory->fingerprint) ||
        inventory->operating_system[0] == '\0' || inventory->architecture[0] == '\0')
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    (void)memset(output, 0, OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE);
    (void)memcpy(output, inventory->node_id, strlen(inventory->node_id));
    (void)memcpy(output + 64U, inventory->fingerprint, strlen(inventory->fingerprint));
    (void)memcpy(output + 160U, inventory->operating_system, strlen(inventory->operating_system));
    (void)memcpy(output + 224U, inventory->architecture, strlen(inventory->architecture));
    inventory_put_u32(output + 288U, inventory->logical_cpu_count);
    inventory_put_u64(output + 292U, inventory->memory_bytes);
    return OPENCLOUD_CLUSTER_OK;
}

opencloud_cluster_result opencloud_cluster_inventory_decode(
    const unsigned char *payload, size_t payload_length,
    opencloud_cluster_inventory *inventory)
{
    if (payload == NULL || inventory == NULL ||
        payload_length != OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE ||
        memchr(payload, '\0', 64U) == NULL ||
        memchr(payload + 64U, '\0', 96U) == NULL ||
        memchr(payload + 160U, '\0', 64U) == NULL ||
        memchr(payload + 224U, '\0', 64U) == NULL)
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    (void)memset(inventory, 0, sizeof(*inventory));
    (void)memcpy(inventory->node_id, payload, 64U);
    (void)memcpy(inventory->fingerprint, payload + 64U, 96U);
    (void)memcpy(inventory->operating_system, payload + 160U, 64U);
    (void)memcpy(inventory->architecture, payload + 224U, 64U);
    inventory->logical_cpu_count = inventory_get_u32(payload + 288U);
    inventory->memory_bytes = inventory_get_u64(payload + 292U);
    if (!valid_node_id(inventory->node_id) || !valid_fingerprint(inventory->fingerprint) ||
        inventory->operating_system[0] == '\0' || inventory->architecture[0] == '\0')
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    return OPENCLOUD_CLUSTER_OK;
}

opencloud_cluster_result opencloud_cluster_inventory_apply(
    opencloud_cluster *cluster, const opencloud_cluster_inventory *inventory,
    const char *authenticated_peer_fingerprint)
{
    size_t i;
    opencloud_cluster_peer *peer = NULL;
    if (cluster == NULL || inventory == NULL || authenticated_peer_fingerprint == NULL ||
        memchr(authenticated_peer_fingerprint, '\0', OPENCLOUD_CLUSTER_FINGERPRINT_SIZE) == NULL ||
        memchr(inventory->node_id, '\0', sizeof(inventory->node_id)) == NULL ||
        memchr(inventory->fingerprint, '\0', sizeof(inventory->fingerprint)) == NULL ||
        memchr(inventory->operating_system, '\0', sizeof(inventory->operating_system)) == NULL ||
        memchr(inventory->architecture, '\0', sizeof(inventory->architecture)) == NULL ||
        !valid_node_id(inventory->node_id) || !valid_fingerprint(inventory->fingerprint) ||
        inventory->operating_system[0] == '\0' || inventory->architecture[0] == '\0')
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    for (i = 0U; i < cluster->peer_count; ++i) {
        if (strcmp(cluster->peers[i].node_id, inventory->node_id) == 0) {
            peer = &cluster->peers[i];
            break;
        }
    }
    if (peer == NULL) return OPENCLOUD_CLUSTER_ERROR_NOT_APPROVED;
    if (strcmp(peer->fingerprint, inventory->fingerprint) != 0 ||
        strcmp(inventory->fingerprint, authenticated_peer_fingerprint) != 0)
        return OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH;
    if (peer->role != OPENCLOUD_CLUSTER_ROLE_WORKER)
        return OPENCLOUD_CLUSTER_ERROR_UNAUTHORIZED;
    if (peer->state != OPENCLOUD_CLUSTER_PEER_ONLINE)
        return OPENCLOUD_CLUSTER_ERROR_NOT_MEMBER;
    (void)memcpy(peer->operating_system, inventory->operating_system,
                 sizeof(peer->operating_system));
    (void)memcpy(peer->architecture, inventory->architecture,
                 sizeof(peer->architecture));
    peer->logical_cpu_count = inventory->logical_cpu_count;
    peer->memory_bytes = inventory->memory_bytes;
    return OPENCLOUD_CLUSTER_OK;
}

opencloud_cluster_result opencloud_cluster_inventory_send(
    opencloud_tls_channel *channel, const opencloud_cluster_inventory *inventory)
{
    unsigned char payload[OPENCLOUD_CLUSTER_INVENTORY_PAYLOAD_SIZE];
    if (channel == NULL ||
        opencloud_cluster_inventory_encode(inventory, payload, sizeof(payload)) !=
            OPENCLOUD_CLUSTER_OK)
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    if (opencloud_protocol_send(channel, OPENCLOUD_MESSAGE_CLUSTER_INVENTORY,
            payload, (uint32_t)sizeof(payload)) != OPENCLOUD_TRANSPORT_OK)
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    return OPENCLOUD_CLUSTER_OK;
}

opencloud_cluster_result opencloud_cluster_send(
    opencloud_tls_channel *channel, uint16_t message_type,
    const char *node_id, const char *fingerprint)
{
    opencloud_cluster_event event;
    unsigned char payload[OPENCLOUD_CLUSTER_PEER_PAYLOAD_SIZE];
    if (channel == NULL || node_id == NULL || fingerprint == NULL ||
        !valid_message_type(message_type))
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    (void)memset(&event, 0, sizeof(event));
    event.message_type = message_type;
    if (!copy_identity_field(event.node_id, sizeof(event.node_id), node_id) ||
        !copy_identity_field(event.fingerprint, sizeof(event.fingerprint), fingerprint))
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    if (opencloud_cluster_event_encode(&event, payload, sizeof(payload)) != OPENCLOUD_CLUSTER_OK)
        return OPENCLOUD_CLUSTER_ERROR_ARGUMENT;
    if (opencloud_protocol_send(channel, message_type, payload, (uint32_t)sizeof(payload)) !=
        OPENCLOUD_TRANSPORT_OK)
        return OPENCLOUD_CLUSTER_ERROR_PROTOCOL;
    return OPENCLOUD_CLUSTER_OK;
}

const char *opencloud_cluster_result_name(opencloud_cluster_result result)
{
    switch (result) {
    case OPENCLOUD_CLUSTER_OK: return "ok";
    case OPENCLOUD_CLUSTER_ERROR_ARGUMENT: return "invalid argument";
    case OPENCLOUD_CLUSTER_ERROR_CAPACITY: return "peer capacity reached";
    case OPENCLOUD_CLUSTER_ERROR_NOT_APPROVED: return "peer is not approved";
    case OPENCLOUD_CLUSTER_ERROR_NOT_MEMBER: return "peer has not joined";
    case OPENCLOUD_CLUSTER_ERROR_IDENTITY_MISMATCH: return "peer identity mismatch";
    case OPENCLOUD_CLUSTER_ERROR_PROTOCOL: return "invalid cluster protocol message";
    case OPENCLOUD_CLUSTER_ERROR_UNAUTHORIZED: return "peer role is not authorized";
    default: return "unknown cluster error";
    }
}


/* A coordinator restart invalidates all volatile membership leases. Inventory
 * remains useful as last-known data, but every trusted peer must JOIN again. */
void opencloud_cluster_recover(opencloud_cluster *cluster)
{
    size_t i;
    if (cluster == NULL) return;
    for (i = 0U; i < cluster->peer_count; ++i) {
        cluster->peers[i].state = OPENCLOUD_CLUSTER_PEER_APPROVED;
        cluster->peers[i].last_seen_seconds = 0U;
    }
}
