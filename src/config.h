/*
 * 文件：config.h
 * 作用：由 configure 脚本根据 config.h.in 自动生成的编译期配置头文件。
 * 所属子系统：构建系统（autotools / configure）。
 * 关键宏/数据结构：HAVE_* 系列宏（标识本机编译环境具备的库、头文件、函数，
 *   例如 HAVE_BOOST、HAVE_RCSC_TYPES_H、HAVE_FLOOR 等）、PACKAGE_* 宏
 *   （包名、版本、缺陷报告地址等）、VERSION 宏。
 * 关键设计点：本文件不手写，由 ./configure 自动生成；源码通过
 *   #ifdef HAVE_CONFIG_H 并在首部 #include <config.h> 来按平台条件启用功能。
 *   请勿手动修改本文件，否则会被重新生成覆盖。
 */

/* config.h.  Generated from config.h.in by configure.  */
/* config.h.in.  Generated from configure.ac by autoheader.  */

/* define if the Boost library is available */
#define HAVE_BOOST /**/

/* Define to 1 if you have the `floor' function. */
#define HAVE_FLOOR 1

/* Define to 1 if you have the <inttypes.h> header file. */
#define HAVE_INTTYPES_H 1

/* Define to 1 if you have the `rcsc_gz' library (-lrcsc_gz). */
#define HAVE_LIBRCSC_GZ 1

/* Define to 1 if you have the `z' library (-lz). */
/* #undef HAVE_LIBZ */

/* Define to 1 if you have the <memory.h> header file. */
#define HAVE_MEMORY_H 1

/* Define to 1 if you have the `pow' function. */
#define HAVE_POW 1

/* Define to 1 if you have the <rcsc/types.h> header file. */
#define HAVE_RCSC_TYPES_H 1

/* Define to 1 if you have the `sqrt' function. */
#define HAVE_SQRT 1

/* Define to 1 if stdbool.h conforms to C99. */
#define HAVE_STDBOOL_H 1

/* Define to 1 if you have the <stdint.h> header file. */
#define HAVE_STDINT_H 1

/* Define to 1 if you have the <stdlib.h> header file. */
#define HAVE_STDLIB_H 1

/* Define to 1 if you have the `strerror' function. */
#define HAVE_STRERROR 1

/* Define to 1 if you have the <strings.h> header file. */
#define HAVE_STRINGS_H 1

/* Define to 1 if you have the <string.h> header file. */
#define HAVE_STRING_H 1

/* Define to 1 if you have the <sys/stat.h> header file. */
#define HAVE_SYS_STAT_H 1

/* Define to 1 if you have the <sys/types.h> header file. */
#define HAVE_SYS_TYPES_H 1

/* Define to 1 if you have the <unistd.h> header file. */
#define HAVE_UNISTD_H 1

/* Define to 1 if the system has the type `_Bool'. */
/* #undef HAVE__BOOL */

/* Name of package */
#define PACKAGE "agent2d"

/* Define to the address where bug reports for this package should be sent. */
#define PACKAGE_BUGREPORT "akky@users.sourceforge.jp"

/* Define to the full name of this package. */
#define PACKAGE_NAME "agent2d"

/* Define to the full name and version of this package. */
#define PACKAGE_STRING "agent2d 3.1.0"

/* Define to the one symbol short name of this package. */
#define PACKAGE_TARNAME "agent2d"

/* Define to the home page for this package. */
#define PACKAGE_URL ""

/* Define to the version of this package. */
#define PACKAGE_VERSION "3.1.0"

/* Define to 1 if you have the ANSI C header files. */
/* #undef STDC_HEADERS */

/* Define to 1 if you can safely include both <sys/time.h> and <time.h>. */
#define TIME_WITH_SYS_TIME 1

/* Version number of package */
#define VERSION "3.1.0"

/* Define to empty if `const' does not conform to ANSI C. */
/* #undef const */

/* Define to `__inline__' or `__inline' if that's what the C compiler
   calls it, or to nothing if 'inline' is not supported under any name.  */
#ifndef __cplusplus
/* #undef inline */
#endif

/* Define to `unsigned int' if <sys/types.h> does not define. */
/* #undef size_t */
