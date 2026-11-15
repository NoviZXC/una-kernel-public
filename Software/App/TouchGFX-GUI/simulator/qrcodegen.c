/*
 * gcc simulator build only: the generated Makefile compiles every .c file
 * under simulator/, but nothing outside the TouchGFX project. The MSVS
 * project compiles ThirdParty/Nayuki/qrcodegen.c directly and must not list
 * this file too, or every qrcodegen_* symbol is defined twice (LNK2005).
 */
#include "../../../ThirdParty/Nayuki/qrcodegen.c"
