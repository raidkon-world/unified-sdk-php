#ifndef FS_MANIFEST_H
#define FS_MANIFEST_H

/* Синхронизировать со списками read/write/path в php-crypt/tools (file-func manifest). */

#define RAIDKON_UNIFIED_FILE_IO_READ_FUNCS(X) \
	X(file_get_contents) \
	X(file) \
	X(readfile) \
	X(highlight_file) \
	X(show_source) \
	X(fopen) \
	X(stat) \
	X(lstat) \
	X(filesize) \
	X(filetype) \
	X(filemtime) \
	X(fileatime) \
	X(filectime) \
	X(fileperms) \
	X(fileowner) \
	X(filegroup) \
	X(fileinode) \
	X(is_link) \
	X(readlink) \
	X(linkinfo) \
	X(is_readable) \
	X(is_writable) \
	X(is_executable) \
	X(disk_free_space) \
	X(diskfreespace) \
	X(disk_total_space) \
	X(dir) \
	X(opendir) \
	X(readdir) \
	X(closedir) \
	X(rewinddir) \
	X(mime_content_type)

#define RAIDKON_UNIFIED_FILE_IO_WRITE_STREAM_FUNCS(X)

#define RAIDKON_UNIFIED_FILE_IO_WRITE_PATH_FUNCS(X) \
	X(file_put_contents) \
	X(chroot) \
	X(mkdir) \
	X(rmdir) \
	X(unlink) \
	X(rename) \
	X(copy) \
	X(link) \
	X(symlink) \
	X(touch) \
	X(chmod) \
	X(chown) \
	X(chgrp) \
	X(tempnam)

#define RAIDKON_UNIFIED_FILE_IO_WRITE_FUNCS(X) \
	RAIDKON_UNIFIED_FILE_IO_WRITE_PATH_FUNCS(X) \
	RAIDKON_UNIFIED_FILE_IO_WRITE_STREAM_FUNCS(X)

/* fake opendir handles: native bypass в manifest_dispatch */
#define RAIDKON_UNIFIED_FILE_IO_AUXILIARY_FUNCS(X) \
	X(readdir) \
	X(closedir) \
	X(rewinddir)

/* path: zetep-file-func-manifest.php → path (кроме chdir/getcwd — отдельные override в override.c). */
#define RAIDKON_UNIFIED_FILE_IO_PATH_FUNCS(X) \
	X(glob) \
	X(realpath) \
	X(scandir) \
	X(is_file) \
	X(is_dir) \
	X(file_exists) \
	X(pathinfo)

#define RAIDKON_UNIFIED_FILE_MANIFEST_FUNCS(X) \
	RAIDKON_UNIFIED_FILE_IO_READ_FUNCS(X) \
	RAIDKON_UNIFIED_FILE_IO_WRITE_FUNCS(X)

#define RAIDKON_UNIFIED_FILE_OVERRIDE_FUNCS(X) \
	RAIDKON_UNIFIED_FILE_MANIFEST_FUNCS(X) \
	RAIDKON_UNIFIED_FILE_IO_PATH_FUNCS(X)

#endif
