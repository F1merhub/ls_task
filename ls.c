#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <pwd.h>
#include <time.h>
#include <locale.h>
#include <langinfo.h>
#include <unistd.h>
#include <sys/socket.h>
#include <linux/stat.h>
#include <fcntl.h>

struct ls_ctx {
    int recursive;
    int dir;
    int long_out;
    int print_dirname;
    int all;
    int inode;
    int numeric;
};

int is_hidden(const char *name) {
    const char *slash = strrchr(name, '/');
    if (slash) {
        return slash[1] == '.';
    }
    return name[0] == '.';
}

char get_file_type(mode_t mode) {
    switch(mode & S_IFMT) {
        case S_IFSOCK: return 's';
        case S_IFLNK:  return 'l';
        case S_IFREG:  return '-';
        case S_IFDIR:  return 'd';
        case S_IFIFO:  return 'f';
        default:       return '?';
    }
}

int ls_print(struct ls_ctx *ctx, struct stat *st, const char *name, const char *path);
int ls_base(struct ls_ctx *ctx, const char *path, char ***dirs, int *dir_count);
int ls(struct ls_ctx *ctx, const char **paths, int path_count);

void parse_arguments(struct ls_ctx *ctx, int argc, const char *argv[], 
                     const char ***paths_ptr, int *path_count_ptr) {
    memset(ctx, 0, sizeof(struct ls_ctx));
    
    const char **paths = NULL;
    int path_count = 0;
    
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-a") == 0 || strcmp(argv[i], "--all") == 0) {
            ctx->all = 1;
        } else if (strcmp(argv[i], "-l") == 0 || strcmp(argv[i], "--long") == 0) {
            ctx->long_out = 1;
        } else if (strcmp(argv[i], "-R") == 0 || strcmp(argv[i], "--recursive") == 0) {
            ctx->recursive = 1;
        } else if (strcmp(argv[i], "-i") == 0 || strcmp(argv[i], "--inode") == 0) {
            ctx->inode = 1;
        } else if (strcmp(argv[i], "-n") == 0 || strcmp(argv[i], "--numeric") == 0) {
            ctx->numeric = 1;
        } else if (strcmp(argv[i], "-d") == 0 || strcmp(argv[i], "--directory") == 0) {
            ctx->dir = 1;
        } else if (argv[i][0] != '-') {
            paths = realloc(paths, (path_count + 1) * sizeof(char *));
            paths[path_count++] = argv[i];
        }
    }
    
    if (path_count == 0) {
        paths = malloc(sizeof(char *));
        paths[0] = ".";
        path_count = 1;
    }
    
    *paths_ptr = paths;
    *path_count_ptr = path_count;
}

int ls_print(struct ls_ctx *ctx, struct stat *st, const char *name, const char *path) {
    if (ctx->inode) {
        printf("%6lu ", st->st_ino);
    }

    char file_type = get_file_type(st->st_mode);
    if (ctx->long_out) {
        printf("%c %o %lu ", file_type, st->st_mode & 0777, st->st_nlink);

        struct passwd* uid_passwd = getpwuid(st->st_uid);
        struct passwd* gid_passwd = getpwuid(st->st_gid);

        if (ctx->numeric) {
            printf("%d %d ", st->st_uid, st->st_gid);
        } else {
            printf("%s %s ", uid_passwd->pw_name, gid_passwd->pw_name);
        }

        char datestring[256];
        struct tm *tm = localtime(&st->st_mtime);
        strftime(datestring, sizeof(datestring), nl_langinfo(D_T_FMT), tm);

        printf("%8ld %s ", st->st_size, datestring);
    } else {
        printf("\t");
    }

    printf("%s", name);
    if (file_type == 'l') {
        char buffer[1024];
        int link_bytes = readlink(path, buffer, sizeof(buffer) - 1);
        if (link_bytes > 0) {
            buffer[link_bytes] = '\0';
            printf(" -> %s", buffer);
        }
    }

    printf("\n");
    return 0;
}

int ls_base(struct ls_ctx *ctx, const char *path, char ***dirs, int *dir_count) {
    struct stat st;
    
    if (lstat(path, &st) < 0) {
        perror(path);
        return 1;
    }

    if (get_file_type(st.st_mode) != 'd') {
        return ls_print(ctx, &st, path, path);
    }

    if (ctx->print_dirname) {
        printf("%s:\n", path);
    }

    DIR *dir = opendir(path);
    if (!dir) {
        perror(path);
        return 1;
    }

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        const char *name = entry->d_name;
        char new_path[1024];
        snprintf(new_path, sizeof(new_path), "%s/%s", path, name);
        
        if (lstat(new_path, &st) == 0) {
            if (!is_hidden(name) || ctx->all) {
                if (ctx->recursive && get_file_type(st.st_mode) == 'd' && 
                    strcmp(name, ".") != 0 && strcmp(name, "..") != 0) {
                    
                    *dirs = realloc(*dirs, (*dir_count + 1) * sizeof(char *));
                    (*dirs)[*dir_count] = strdup(new_path);
                    (*dir_count)++;
                }
                ls_print(ctx, &st, name, new_path);
            }
        }
    }

    closedir(dir);
    return 0;
}

int ls(struct ls_ctx *ctx, const char **paths, int path_count) {
    char **dirs = NULL;
    int dir_count = 0;
    int dir_capacity = 0;
    
    for (int i = path_count - 1; i >= 0; i--) {
        dirs = realloc(dirs, (dir_count + 1) * sizeof(char *));
        dirs[dir_count++] = strdup(paths[i]);
    }

    int processed = 0;
    while (processed < dir_count) {
        const char *path = dirs[processed];
        
        if (processed > 0 && processed < path_count) {
            printf("\n");
        }
        
        ls_base(ctx, path, &dirs, &dir_count);
        processed++;
        
        free((char *)path);
    }
    
    free(dirs);
    return 0;
}

int main(int argc, const char *argv[]) {
    struct ls_ctx ctx;
    const char **paths = NULL;
    int path_count = 0;
    
    parse_arguments(&ctx, argc, argv, &paths, &path_count);
    
    ctx.print_dirname = (ctx.recursive || path_count > 1);

    int result = ls(&ctx, paths, path_count);
    
    free(paths);
    return result;
}