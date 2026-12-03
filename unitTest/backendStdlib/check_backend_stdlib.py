#!/usr/bin/env python3

# This file is part of Verrou, a FPU instrumentation tool.
# Copyright (C) 2026 EDF
#   B. Lathuilière <bruno.lathuiliere@edf.fr>
# License: GNU General Public License version 3 or later (see vr_clo.c).

"""No backend calls a service of interflop_stdlib (malloc, getenv, printf,
strto*...), the libc or the core of Valgrind during an arithmetic operation.

Static analysis of the compiled objects of the backends (and of the
interflop helpers they use): call graph from the disassembly (direct calls
and jumps) and from the relocations (function pointers such as
interflop_malloc), closure from the arithmetic entry points
interflop_<backend>_<add|sub|mul|div|sqrt|madd|cast_double_to_float>_<float|double>[_<MODE>].

Allowed: the handlers of the events (NaN, Inf, max float, cancellation,
denormal numbers, debug print), interflop_panic (end of the process), and
the math functions of the compiler support (libgcc, libquadmath).

  check_backend_stdlib.py OBJECT...   exit code 1 if a forbidden call is found
"""

import re
import subprocess
import sys

ENTRY = re.compile(r"^interflop_\w+?_(add|sub|mul|div|sqrt|madd|cast_double_to_float)_(float|double)(_[A-Z_]+)?$")

ALLOWED_INTERFLOP = {
    "interflop_nanHandler", "interflop_infHandler", "interflop_maxHandler",
    "interflop_cancellationHandler", "interflop_denormalHandler", "interflop_debug_print_op",
    "interflop_panic",
}
# services of interflop_stdlib.h (pointers set by the frontend)
STDLIB = re.compile(r"^interflop_(malloc|calloc|free|fopen|fclose|fgets|fprintf|vfprintf|sprintf|vwarnx|"
                    r"strcmp|strcasecmp|strtol|strtod|strcpy|strncpy|strerror|strtok_r|getenv|gettid|exit|"
                    r"argp_parse|gettimeofday|register_printf_specifier|set_handler)$")
# libc (direct calls, through the PLT or not)
LIBC = re.compile(r"^(malloc|calloc|realloc|free|printf|fprintf|sprintf|snprintf|vfprintf|puts|fputs|fwrite|"
                  r"write|read|open|fopen|fclose|getenv|setenv|strto\w+|ato\w|str\w+|mem\w+|abort|exit|_exit|"
                  r"pthread_\w+|__cxa_\w+|_Znw\w*|_Zdl\w*|operator new|operator delete|"
                  r"std::\w+)$")
VALGRIND = re.compile(r"^vgPlain_\w+$")

FUNC = re.compile(r"^[0-9a-f]+ <([^>]+)>:$")
CALL = re.compile(r"\s(?:call|callq|jmp|jmpq|bl|b|b\.\w+|tail)\s+[0-9a-f]+ <([^>+]+)(?:\+0x[0-9a-f]+)?>")
RELOC = re.compile(r"\sR_\w+\s+([^\s+-]+?)(?:[-+]0x[0-9a-f]+)?$")


def graph(objects):
    """{function: set of referenced symbols}"""
    refs = {}
    for obj in objects:
        out = subprocess.run(["objdump", "-dr", "--no-show-raw-insn", obj], stdout=subprocess.PIPE,
                             universal_newlines=True, check=True).stdout
        current = None
        for line in out.splitlines():
            m = FUNC.match(line)
            if m:
                current = m.group(1)
                refs.setdefault(current, set())
                continue
            if current is None:
                continue
            for rx in (CALL, RELOC):
                m = rx.search(line)
                if m and m.group(1) != current and not m.group(1).startswith("."):
                    refs[current].add(m.group(1))
    return refs


def forbidden(sym):
    if sym in ALLOWED_INTERFLOP:
        return False
    return bool(STDLIB.match(sym) or LIBC.match(sym) or VALGRIND.match(sym))


def main(objects):
    refs = graph(objects)
    entries = sorted(f for f in refs if ENTRY.match(f))
    if not entries:
        print("no arithmetic entry point found in", " ".join(objects))
        return 2
    errors = 0
    for entry in entries:
        seen = {entry: None}   # function -> caller (path)
        todo = [entry]
        while todo:
            f = todo.pop()
            for s in refs.get(f, ()):
                if s in seen:
                    continue
                seen[s] = f
                if forbidden(s):
                    path = [s]
                    while seen[path[-1]] is not None:
                        path.append(seen[path[-1]])
                    print("FORBIDDEN: %s" % " <- ".join(path))
                    errors += 1
                elif s in refs:
                    todo.append(s)
    print("%d arithmetic entry points, %d forbidden call(s)" % (len(entries), errors))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
