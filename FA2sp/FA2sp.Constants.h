#pragma once

#define __str(x) __str_(x)
#define __str_(x) #x

#define PRODUCT_MAJOR 1
#define PRODUCT_MINOR 6
#define PRODUCT_REVISION 3

#define HE_PRODUCT_MAJOR 1
#define HE_PRODUCT_MINOR 5
#define HE_PRODUCT_REVISION 3

// Version numbers are deliberately suppressed for this build.
// Debug used to print the raw __DATE__/__TIME__ token soup (which rendered as
// garbage in the Syringe banner and the window title), and Release printed a
// number that does not belong to this custom build. Both are blank now.
#define PRODUCT_STR ""
#define HE_PRODUCT_STR ""

// Kept as a bare token sequence (no quotes) because callers wrap it in __str().
#define HDM_PRODUCT_VERSION HDM Edition
// 程序名沿用 HDM1.5.3 源码里的写法（Final Alert 2 SP: HDM Edition 1.5.x），
// 末尾追加本分支标记 FSSEX（FallingStarsEX）。
// 这一个宏同时决定：语言包 %9 展开后的窗口标题、加载界面版本行、崩溃报告头。
#define PROGRAM_TITLE Final Alert 2 SP: HDM Edition 1.5.3 FSSEX
#define DISPLAY_STR PRODUCT_STR
#define PRODUCT_NAME "FA2sp"
// 崩溃报告头用的短标识，与 PROGRAM_TITLE 同一套说法。
#define VERSION_STRVER "HDM Edition 1.5.3 FSSEX"

// 启动框（CLoading 的 Version: 行）直接显示上面这串名字，不再单独写死。
#define LOADING_VERSION __str(PROGRAM_TITLE)
#define LOADING_AUTHOR "FA2 by Matthias Wagner - FA2sp by secsome"
#define LOADING_WEBSITE "Github Repository: https://github.com/secsome/FA2sp"

#define APPLY_INFO "Found Final Alert 2 version 1.02. Applying FA2sp."

#define MUTEX_HASH_VAL "b8097bca8590a4f46c975ebb43503aab2243ce7f1c87f12f7984dbe1"

#define MUTEX_INIT_ERROR_MSG L"The program has already launched! Some function may work not correctly. Do you still want to launch it?\n程序已经启动！有些功能可能不会正确工作，确认要继续吗？"
#define MUTEX_INIT_ERROR_TIT L"FA2sp Init Checker"



