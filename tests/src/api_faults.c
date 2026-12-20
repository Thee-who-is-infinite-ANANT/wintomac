// Crashes a program catches itself: vectored handlers and RaiseException.
#include <stdio.h>
#include <windows.h>

static int seen;
static LONG CALLBACK handler(EXCEPTION_POINTERS *x) {
    DWORD code = x->ExceptionRecord->ExceptionCode;
    seen++;
    if (code == 0xE0001234) {
        printf("raised: %lu args, first %llu\n", x->ExceptionRecord->NumberParameters, (unsigned long long)x->ExceptionRecord->ExceptionInformation[0]);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static LONG CALLBACK second(EXCEPTION_POINTERS *x) { puts("second handler"); return EXCEPTION_CONTINUE_SEARCH; }

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    PVOID a = AddVectoredExceptionHandler(0, handler), b = AddVectoredExceptionHandler(0, second);
    printf("added %d %d\n", a != NULL, b != NULL);
    ULONG_PTR args[2] = { 77, 88 };
    RaiseException(0xE0001234, 0, 2, args);
    puts("continued");
    PVOID c = AddVectoredExceptionHandler(1, second);      // goes to the front of the line
    RaiseException(0xE0001234, 0, 2, args);
    printf("removed %d\n", (int)RemoveVectoredExceptionHandler(c));
    printf("removed %d\n", (int)RemoveVectoredExceptionHandler(a));
    printf("handlers ran %d\n", seen);
    printf("filter %d\n", SetUnhandledExceptionFilter(NULL) != (void *)1);
    return 0;
}
