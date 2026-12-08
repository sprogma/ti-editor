/* ============================================================================
 *
 *     #define BESTASSERT_IMPLEMENTATION
 *     #include "bestassert.h"
 *
 * Opt-out:
 *     BESTASSERT_NO_SIGNAL_HANDLERS
 *
 * ========================================================================== */
#ifndef BESTASSERT_H
#define BESTASSERT_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <assert.h>
#include <stdatomic.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BESTASSERT_ACTION_CONTINUE      = 0,
    BESTASSERT_ACTION_TERMINATE     = 1,
    BESTASSERT_ACTION_DEBUGGER      = 2,
    BESTASSERT_ACTION_IGNORE_ALWAYS = 3
} bestassert_action_t;

bestassert_action_t bestassert_handle(
    const char *file, int line, const char *function,
    const char *expr, int count, const char *signal_name, int is_fatal, int is_assert);

#ifdef __cplusplus
}
#endif

#define BESTASSERT(expr)                                                                      \
    do {                                                                                      \
        static atomic_int _ba_count  = 0;                                                     \
        static int _ba_ignore = 0;                                                            \
        if (!(expr) && !_ba_ignore) {                                                         \
            int _ba_new = atomic_fetch_add_explicit(&_ba_count, 1, memory_order_relaxed) + 1; \
            bestassert_action_t _ba_act = bestassert_handle(                                  \
                __FILE__, __LINE__, __PRETTY_FUNCTION__,                                      \
                #expr, _ba_new, NULL, 0, 1);                                                  \
            if (_ba_act == BESTASSERT_ACTION_TERMINATE)      exit(3);                         \
            if (_ba_act == BESTASSERT_ACTION_IGNORE_ALWAYS)  _ba_ignore = 1;                  \
        }                                                                                     \
    } while (0)

#define BESTPANIC()                                                                           \
    do {                                                                                      \
        bestassert_action_t _ba_act = bestassert_handle(                                      \
            __FILE__, __LINE__, __PRETTY_FUNCTION__,                                          \
            "<panic>", 1, NULL, 1, 0);                                                        \
        if (_ba_act == BESTASSERT_ACTION_TERMINATE)      exit(3);                             \
        puts("Unable to continue from panic");                                                \
        exit(3);                                                                              \
    } while (0)

#ifdef assert
    #undef assert
#endif
#ifdef NDEBUG
    #define assert(expr) ((void)sizeof(expr))
#else
    #define assert(expr) BESTASSERT(expr)
#endif

#ifdef panic
    #undef panic
#endif
#ifdef NDEBUG
    #define panic() __builtin_unreachable();
#else
    #define panic() BESTPANIC()
#endif

#ifdef BESTASSERT_IMPLEMENTATION

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <windows.h>
    #include <winternl.h>
    #include <malloc.h>
    #include <stdio.h>
    #include <stdint.h>
    #include <io.h>
#else
    #include <unistd.h>
    #include <sys/types.h>
    #include <sys/wait.h>
    #include <errno.h>
    #include <signal.h>
    #include <fcntl.h>
    #include <threads.h>
#endif

__attribute__((noinline)) 
void ba_lock_ui(void);
void ba_unlock_ui(void);

#define BA_TEMP_BUF 1024

#define BA_RED     "\033[1;31m"
#define BA_GREEN   "\033[1;32m"
#define BA_YELLOW  "\033[1;33m"
#define BA_MAGENTA "\033[1;35m"
#define BA_CYAN    "\033[1;36m"
#define BA_BOLD    "\033[1m"
#define BA_RESET   "\033[0m"

#ifdef _WIN32
static void ba_exe_part(char *dst, size_t dst_sz, const char *path)
{
    for (const char *p = path; *p; ++p) {
        if (*p == '\\' || *p == '/') {
            snprintf(dst, dst_sz, "\"%s\"", path);
            return;
        }
    }
    snprintf(dst, dst_sz, "%s", path);
}
#endif

static int ba_mktemp(char *buf)
{
#ifdef _WIN32
    char dir[MAX_PATH];
    if (!GetTempPathA(sizeof(dir), dir)) return -1;
    if (!GetTempFileNameA(dir, "bsa", 0, buf)) return -1;
    return 0;
#else
    strcpy(buf, "/tmp/bestassert_XXXXXX");
    int fd = mkstemp(buf);
    if (fd < 0) return -1;
    close(fd);
    return 0;
#endif
}

static int ba_write_py(const char *path, unsigned long pid, const char *add_code, int is_assert)
{
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f,
        "import os\n"
        "import sys\n"
        "import threading\n"
        "def start_filter():\n"
        "    if getattr(start_filter, '_initialized', False):\n"
        "        return\n"
        "    start_filter._initialized = True\n"
        "    orig_stderr_fd = os.dup(2)\n"
        "    r_fd, w_fd = os.pipe()\n"
        "    os.dup2(w_fd, 2)\n"
        "    os.close(w_fd)\n"
        "    sys.stderr = os.fdopen(orig_stderr_fd, 'w', encoding='utf-8', errors='replace', buffering=1)\n"
        "    real_stderr = os.fdopen(orig_stderr_fd, 'wb', buffering=0, closefd=False)\n"
        "    target_bytes = b'which does not have a complete definition.'\n"
        "    def reader():\n"
        "        with os.fdopen(r_fd, 'rb') as pipe_in:\n"
        "            for line in pipe_in:\n"
        "                if target_bytes not in line:\n"
        "                    real_stderr.write(line)\n"
        "                    real_stderr.flush()\n"
        "    t = threading.Thread(target=reader, daemon=True)\n"
        "    t.start()\n"
        "    start_filter._thread = t\n"
        "start_filter()\n"
        "target = lldb.debugger.CreateTarget('')\n"
        "target.AttachToProcessWithID(lldb.SBListener(), %lu, lldb.SBError())\n"
        "process = target.GetProcess()\n"
        "is_assert = %d\n"
        "foundSymbols = False\n"
        "for ti in range(process.GetNumThreads()):\n"
        "    t = process.GetThreadAtIndex(ti)\n"
        "    num_frames = t.GetNumFrames()\n"
        "    names = [t.GetFrameAtIndex(i).GetFunctionName() or '' for i in range(num_frames)]\n"
        "    if any('ba_lock_ui' in fn for fn in names):\n"
        "        continue\n"
        "    target_idx = None\n"
        "    if not is_assert:\n"
        "        for i, name in enumerate(names):\n"
        "            if 'KiUserExceptionDispatcher' in name or 'ba_posix_signal' in name:\n"
        "                idx = i + 1\n"
        "                skip_tokens = ('__restore_rt', '_sigtramp', '__kernel_rt_sigreturn', 'gsignal', 'raise', 'abort')\n"
        "                while idx < num_frames and any(tok in names[idx] for tok in skip_tokens):\n"
        "                    idx += 1\n"
        "                target_idx = idx if idx < num_frames else (num_frames - 1 if num_frames > 0 else 0)\n"
        "                break\n"
        "    if target_idx is None:\n"
        "        for i, name in enumerate(names):\n"
        "            if 'bestassert_handle' in name:\n"
        "                target_idx = i + 1 if i + 1 < num_frames else i\n"
        "                break\n"
        "    if target_idx is not None:\n"
        "        process.SetSelectedThread(t)\n"
        "        t.SetSelectedFrame(target_idx)\n"
        "        foundSymbols = True\n"
        "        break\n"
        "if not foundSymbols:\n"
        "    print('\\033[33mWARING: Cannot find symbols in any thread backtrace. The program is probably compiled without debug info. Auto detecting frame was disabled\\033[0m')\n"
        "%s\n",
        pid, is_assert ? 1 : 0, add_code);
    fclose(f);
    return 0;
}

static int ba_write_cmd(const char *path, const char *py_path, const char *extra)
{
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "script exec(open(r'%s').read())\n", py_path);
    fputs(extra, f);
    fclose(f);
    return 0;
}

static void ba_unlink(const char *path)
{
    if (!path || !path[0]) return;
#ifdef _WIN32
    DeleteFileA(path);
#else
    unlink(path);
#endif
}

static void ba_lldb_print_backtrace(int is_assert)
{
    fflush(stdout);
    fflush(stderr);

    char py_path[BA_TEMP_BUF]  = {0};
    char cmd_path[BA_TEMP_BUF] = {0};

#ifdef _WIN32
    unsigned long pid = GetCurrentProcessId();
#else
    unsigned long pid = getpid();
#endif

    if (ba_mktemp(py_path) < 0) return;
#define BA_COMMON_STACK_TRACE \
                    "def ba_smart_bt():\n" \
                    "    process = lldb.debugger.GetSelectedTarget().GetProcess()\n" \
                    "    t = process.GetSelectedThread()\n" \
                    "    num_frames = t.GetNumFrames()\n" \
                    "    names = [t.GetFrameAtIndex(i).GetFunctionName() or '' for i in range(num_frames)]\n" \
                    "    if any('ba_lock_ui' in fn for fn in names):\n" \
                    "        for ti in range(process.GetNumThreads()):\n" \
                    "            cand = process.GetThreadAtIndex(ti)\n" \
                    "            c_names = [cand.GetFrameAtIndex(i).GetFunctionName() or '' for i in range(cand.GetNumFrames())]\n" \
                    "            if not any('ba_lock_ui' in fn for fn in c_names) and any('bestassert_handle' in fn for fn in c_names):\n" \
                    "                t = cand\n" \
                    "                num_frames = len(c_names)\n" \
                    "                names = c_names\n" \
                    "                process.SetSelectedThread(t)\n" \
                    "                break\n" \
                    "    start_idx = 0\n" \
                    "    found = False\n" \
                    "    if not is_assert:\n" \
                    "        for i, name in enumerate(names):\n" \
                    "            if 'KiUserExceptionDispatcher' in name or 'ba_posix_signal' in name:\n" \
                    "                idx = i + 1\n" \
                    "                skip_tokens = ('__restore_rt', '_sigtramp', '__kernel_rt_sigreturn', 'gsignal', 'raise', 'abort')\n" \
                    "                while idx < num_frames and any(tok in names[idx] for tok in skip_tokens):\n" \
                    "                    idx += 1\n" \
                    "                start_idx = idx\n" \
                    "                found = True\n" \
                    "                break\n" \
                    "    if not found:\n" \
                    "        for i, name in enumerate(names):\n" \
                    "            if 'bestassert_handle' in name:\n" \
                    "                start_idx = i + 1\n" \
                    "                break\n" \
                    "    if start_idx >= num_frames:\n" \
                    "        start_idx = num_frames - 1 if num_frames > 0 else 0\n" \
                    "    visible = num_frames - start_idx\n" \
                    "    top_count = 20\n" \
                    "    bottom_count = 20\n" \
                    "    if visible <= top_count + bottom_count:\n" \
                    "        lldb.debugger.HandleCommand(f\"thread backtrace -s {start_idx}\")\n" \
                    "        return\n" \
                    "    ci = lldb.debugger.GetCommandInterpreter()\n" \
                    "    res1 = lldb.SBCommandReturnObject()\n" \
                    "    res2 = lldb.SBCommandReturnObject()\n" \
                    "    ci.HandleCommand(f\"thread backtrace -s {start_idx} -c {top_count}\", res1)\n" \
                    "    start_bottom = num_frames - bottom_count\n" \
                    "    ci.HandleCommand(f\"thread backtrace -s {start_bottom} -c {bottom_count}\", res2)\n" \
                    "    print(res1.GetOutput().rstrip(\"\\n\"))\n" \
                    "    skipped = visible - (top_count + bottom_count)\n" \
                    "    print(f\"    <... skipped {skipped} frames ...>\")\n" \
                    "    out2_lines = res2.GetOutput().splitlines()\n" \
                    "    if out2_lines and \"thread #\" in out2_lines[0]:\n" \
                    "        out2_lines = out2_lines[1:]\n" \
                    "    print(\"\\n\".join(out2_lines), flush=True)\n" \
                    "ba_smart_bt()\n" \
                    "lldb.debugger.HandleCommand(\"fr se -r 0\")\n"
    if (!is_assert && 
        ba_write_py(py_path, pid, 
                    BA_COMMON_STACK_TRACE
                    "lldb.SBDebugger.SetInternalVariable(\"auto-confirm\", \"true\", lldb.debugger.GetInstanceName())\n", is_assert) < 0) goto done;
    if (is_assert && 
        ba_write_py(py_path, pid,
                    BA_COMMON_STACK_TRACE
                    "lldb.SBDebugger.SetInternalVariable(\"auto-confirm\", \"true\", lldb.debugger.GetInstanceName())\n"
                    "if foundSymbols:\n"
                    "    import re, os\n"
                    "    def fmt_val(v, depth=0):\n"
                    "        if not v.IsValid():\n"
                    "            return '<invalid>'\n"
                    "        if v.GetValue() is not None:\n"
                    "            return v.GetValue()\n"
                    "        if v.GetSummary() is not None:\n"
                    "            return v.GetSummary()\n"
                    "        n = v.GetNumChildren()\n"
                    "        if n > 0:\n"
                    "            if depth > 2:\n"
                    "                return '{...}'\n"
                    "            parts = []\n"
                    "            for idx in range(min(n, 16)):\n"
                    "                ch = v.GetChildAtIndex(idx)\n"
                    "                cname = ch.GetName()\n"
                    "                cval = fmt_val(ch, depth + 1)\n"
                    "                parts.append(f'{cname} = {cval}' if cname else cval)\n"
                    "            if n > 16:\n"
                    "                parts.append('...')\n"
                    "            return '{ ' + ', '.join(parts) + ' }'\n"
                    "        s = str(v)\n"
                    "        return s.split(' = ', 1)[1] if ' = ' in s else s\n"
                    "\n"
                    "    def format_var_tree(label, val):\n"
                    "        tname = val.GetTypeName() or ''\n"
                    "        lines = [f'  \\033[36m{label}\\033[0m \\033[90m({tname})\\033[0m = {fmt_val(val)}']\n"
                    "        cur = val\n"
                    "        chain = []\n"
                    "        seen_addrs = set()\n"
                    "        for _ in range(6):\n"
                    "            if not cur.IsValid() or not cur.TypeIsPointerType():\n"
                    "                break\n"
                    "            addr = cur.GetValueAsUnsigned(0)\n"
                    "            if addr == 0 or addr in seen_addrs:\n"
                    "                break\n"
                    "            seen_addrs.add(addr)\n"
                    "            pt = cur.GetType().GetPointeeType()\n"
                    "            if pt.IsValid() and pt.GetBasicType() == lldb.eBasicTypeVoid:\n"
                    "                break\n"
                    "            deref = cur.Dereference()\n"
                    "            if not deref.IsValid() or deref.GetError().Fail():\n"
                    "                break\n"
                    "            dtname = deref.GetTypeName() or ''\n"
                    "            dval = fmt_val(deref)\n"
                    "            if '<invalid>' in dval:\n"
                    "                break\n"
                    "            chain.append((dtname, dval))\n"
                    "            cur = deref\n"
                    "        for idx, (dt, dv) in enumerate(chain):\n"
                    "            branch = '\\u2514\\u2500' if idx == len(chain) - 1 else '\\u251c\\u2500'\n"
                    "            lines.append(f'    \\033[90m{branch} ({dt})\\033[0m = {dv}')\n"
                    "        return '\\n'.join(lines)\n"
                    "\n"
                    "    def find_top_cmp(expr):\n"
                    "        p_depth = 0\n"
                    "        b_depth = 0\n"
                    "        c_depth = 0\n"
                    "        in_str = None\n"
                    "        esc = False\n"
                    "        i = 0\n"
                    "        ops = []\n"
                    "        while i < len(expr):\n"
                    "            ch = expr[i]\n"
                    "            if esc:\n"
                    "                esc = False\n"
                    "                i += 1\n"
                    "                continue\n"
                    "            if ch == '\\\\':\n"
                    "                esc = True\n"
                    "                i += 1\n"
                    "                continue\n"
                    "            if in_str:\n"
                    "                if ch == in_str:\n"
                    "                    in_str = None\n"
                    "                i += 1\n"
                    "                continue\n"
                    "            if ch in ('\"', \"'\"):\n"
                    "                in_str = ch\n"
                    "            elif ch == '(':\n"
                    "                p_depth += 1\n"
                    "            elif ch == ')':\n"
                    "                p_depth = max(0, p_depth - 1)\n"
                    "            elif ch == '[':\n"
                    "                b_depth += 1\n"
                    "            elif ch == ']':\n"
                    "                b_depth = max(0, b_depth - 1)\n"
                    "            elif ch == '{':\n"
                    "                c_depth += 1\n"
                    "            elif ch == '}':\n"
                    "                c_depth = max(0, c_depth - 1)\n"
                    "            elif p_depth == 0 and b_depth == 0 and c_depth == 0:\n"
                    "                two = expr[i:i+2]\n"
                    "                if two in ('==', '!=', '<=', '>='):\n"
                    "                    ops.append((i, i+2, two))\n"
                    "                    i += 2\n"
                    "                    continue\n"
                    "                elif ch in ('<', '>') and two not in ('<<', '>>') and (i == 0 or expr[i-1] not in ('-', '<', '>')):\n"
                    "                    ops.append((i, i+1, ch))\n"
                    "            i += 1\n"
                    "        if len(ops) == 1:\n"
                    "            s, e, op = ops[0]\n"
                    "            return expr[:s].strip(), op, expr[e:].strip()\n"
                    "        return None\n"
                    "\n"
                    "    frame = process.GetSelectedThread().GetSelectedFrame()\n"
                    "    le = frame.GetLineEntry()\n"
                    "    if le.IsValid() and le.GetFileSpec().IsValid():\n"
                    "        fs = le.GetFileSpec()\n"
                    "        path = fs.fullpath or os.path.join(fs.GetDirectory() or '', fs.GetFilename() or '')\n"
                    "        line_num = le.GetLine()\n"
                    "        if path and os.path.exists(path) and line_num > 0:\n"
                    "            with open(path, 'r', errors='replace') as f:\n"
                    "                lines = f.readlines()\n"
                    "            cur_idx = line_num - 1\n"
                    "            offsets = [0]\n"
                    "            for d in range(1, 51):\n"
                    "                offsets.extend([-d, d])\n"
                    "            best_expr = None\n"
                    "            for off in offsets:\n"
                    "                idx = cur_idx + off\n"
                    "                if idx < 0 or idx >= len(lines):\n"
                    "                    continue\n"
                    "                m = re.search(r'\\bassert\\s*\\(', lines[idx])\n"
                    "                if not m:\n"
                    "                    continue\n"
                    "                tail = lines[idx][m.end():] + ''.join(lines[idx + 1:min(len(lines), idx + 50)])\n"
                    "                depth = 1\n"
                    "                in_str = None\n"
                    "                esc = False\n"
                    "                end_pos = 0\n"
                    "                end_line = idx\n"
                    "                while end_pos < len(tail) and depth > 0:\n"
                    "                    ch = tail[end_pos]\n"
                    "                    if ch == '\\n':\n"
                    "                        end_line += 1\n"
                    "                    if esc:\n"
                    "                        esc = False\n"
                    "                    elif ch == '\\\\':\n"
                    "                        esc = True\n"
                    "                    elif in_str:\n"
                    "                        if ch == in_str:\n"
                    "                            in_str = None\n"
                    "                    elif ch in ('\"', \"'\"):\n"
                    "                        in_str = ch\n"
                    "                    elif ch == '(':\n"
                    "                        depth += 1\n"
                    "                    elif ch == ')':\n"
                    "                        depth -= 1\n"
                    "                    end_pos += 1\n"
                    "                if depth == 0 and (idx <= cur_idx <= end_line or best_expr is None):\n"
                    "                    best_expr = tail[:end_pos - 1]\n"
                    "                    if idx <= cur_idx <= end_line:\n"
                    "                        break\n"
                    "            if best_expr:\n"
                    "                expr_no_comments = re.sub(r'//.*', ' ', best_expr)\n"
                    "                expr_no_comments = re.sub(r'/\\*.*?\\*/', ' ', expr_no_comments, flags=re.DOTALL)\n"
                    "                expr_clean = re.sub(r'\"(?:\\\\.|[^\"\\\\])*\"|\\'(?:\\\\.|[^\\'\\\\])*\\'', ' \"\" ', expr_no_comments)\n"
                    "                while True:\n"
                    "                    new_expr = re.sub(r'(\\b[a-zA-Z_][a-zA-Z0-9_:]*)\\s*<[^<>()\\[\\];]+>', r'\\1', expr_clean)\n"
                    "                    if new_expr == expr_clean:\n"
                    "                        break\n"
                    "                    expr_clean = new_expr\n"
                    "                cmp_parts = find_top_cmp(expr_clean)\n"
                    "                if cmp_parts:\n"
                    "                    lhs_expr, op, rhs_expr = cmp_parts\n"
                    "                    orig_cmp = find_top_cmp(expr_no_comments)\n"
                    "                    if orig_cmp:\n"
                    "                        lhs_expr, op, rhs_expr = orig_cmp\n"
                    "                    lhs_val = frame.EvaluateExpression(lhs_expr)\n"
                    "                    rhs_val = frame.EvaluateExpression(rhs_expr)\n"
                    "                    if lhs_val.IsValid() and lhs_val.GetError().Success() and rhs_val.IsValid() and rhs_val.GetError().Success():\n"
                    "                        lhs_clean_lbl = re.sub(r'\\s+', ' ', lhs_expr)\n"
                    "                        rhs_clean_lbl = re.sub(r'\\s+', ' ', rhs_expr)\n"
                    "                        print(f'\\033[1mComparison {op}:\\033[0m')\n"
                    "                        print(format_var_tree(lhs_clean_lbl, lhs_val))\n"
                    "                        print(format_var_tree(rhs_clean_lbl, rhs_val))\n"
                    "                printed = []\n"
                    "                keywords = {'true', 'false', 'nullptr', 'NULL', 'sizeof', 'alignof', 'static_cast', 'dynamic_cast', 'const_cast', 'reinterpret_cast', 'and', 'or', 'not', 'const', 'volatile', 'struct', 'class', 'enum', 'unsigned', 'signed', 'int', 'long', 'short', 'char', 'float', 'double', 'bool', 'void', 'size_t'}\n"
                    "                seen = set()\n"
                    "                for vm in re.finditer(r'\\b([a-zA-Z_][a-zA-Z0-9_]*(?:\\s*(?:\\.|->)\\s*[a-zA-Z_][a-zA-Z0-9_]*)*)', expr_clean):\n"
                    "                    raw_path = vm.group(1)\n"
                    "                    var_path = re.sub(r'\\s+', '', raw_path)\n"
                    "                    root = var_path.split('.')[0].split('->')[0]\n"
                    "                    if root in keywords or var_path in seen:\n"
                    "                        continue\n"
                    "                    after = expr_clean[vm.end():].lstrip()\n"
                    "                    if after.startswith('('):\n"
                    "                        continue\n"
                    "                    before = expr_clean[:vm.start()].rstrip()\n"
                    "                    if before.endswith('.') or before.endswith('->') or before.endswith('::'):\n"
                    "                        continue\n"
                    "                    if re.search(r'\\(\\s*(?:const\\s+)?$', before) and re.match(r'^(?:\\s*(?:const|\\*|&))*\\s*\\)\\s*[a-zA-Z0-9_(&*+-]', after):\n"
                    "                        continue\n"
                    "                    seen.add(var_path)\n"
                    "                    val = frame.GetValueForVariablePath(var_path)\n"
                    "                    if val.IsValid() and val.GetError().Success():\n"
                    "                        printed.append(format_var_tree(var_path, val))\n"
                    "                if printed:\n"
                    "                    print('\\033[1mVariables in assert:\\033[0m')\n"
                    "                    print('\\n'.join(printed))\n", is_assert) < 0) goto done;
    if (ba_mktemp(cmd_path) < 0) goto done;
    if (ba_write_cmd(cmd_path, py_path, "quit") < 0) {
        goto done;
     }

#ifdef _WIN32
    {
        char lldb_path[MAX_PATH] = {0};
        if (SearchPathA(NULL, "lldb.exe", NULL, sizeof(lldb_path), lldb_path, NULL) == 0) {
            strcpy(lldb_path, "lldb.exe");
        }

        char exe_part[MAX_PATH + 4];
        ba_exe_part(exe_part, sizeof(exe_part), lldb_path);

        char cmd[2048];
        snprintf(cmd, sizeof(cmd), "%s -e -s \"%s\"", exe_part, cmd_path);

        STARTUPINFOA si = {0};
        si.cb = sizeof(si);

        PROCESS_INFORMATION pi = {0};
        if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
            fprintf(stderr, "bestassert: failed to launch lldb (error %lu)\n", (unsigned long)GetLastError());
            goto done;
        }
        WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
#else
    {
        pid_t child = fork();
        if (child == 0) {
            execlp("lldb", "lldb", "-e", "-s", cmd_path, (char *)NULL);
            _exit(127);
        }
        if (child < 0) {
            fprintf(stderr, "bestassert: failed to fork for lldb\n");
            goto done;
        }
        int status = 0;
        waitpid(child, &status, 0);
        if (WIFEXITED(status) && WEXITSTATUS(status) == 127) {
            fprintf(stderr, "bestassert: lldb not found in PATH\n");
        }
    }
#endif

done:
    ba_unlink(py_path);
    ba_unlink(cmd_path);
}

static void ba_launch_debugger(int is_assert)
{
    fflush(stdout);
    fflush(stderr);

    char py_path[BA_TEMP_BUF]  = {0};
    char cmd_path[BA_TEMP_BUF] = {0};

    #ifdef _WIN32
    unsigned long pid = GetCurrentProcessId();
    #else
    unsigned long pid = getpid();
    #endif

    if (ba_mktemp(py_path) < 0) return;    
    if (ba_write_py(py_path, pid, BA_COMMON_STACK_TRACE, is_assert) < 0) goto done;
    if (ba_mktemp(cmd_path) < 0) goto done;
    if (ba_write_cmd(cmd_path, py_path, "") < 0) {
        goto done;
    }

#ifdef _WIN32
    {
        char lldb_path[MAX_PATH] = {0};
        if (SearchPathA(NULL, "lldb.exe", NULL, sizeof(lldb_path), lldb_path, NULL) == 0) {
            strcpy(lldb_path, "lldb.exe");
        }

        char exe_part[MAX_PATH + 4];
        ba_exe_part(exe_part, sizeof(exe_part), lldb_path);

        char cmd[2048];
        snprintf(cmd, sizeof(cmd), "%s -s \"%s\"", exe_part, cmd_path);

        STARTUPINFOA si = {0};
        si.cb = sizeof(si);

        PROCESS_INFORMATION pi = {0};
        if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
            fprintf(stderr, "bestassert: failed to launch lldb (error %lu)\n", (unsigned long)GetLastError());
            goto done;
        }
        WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
#else
    {
        pid_t child = fork();
        if (child == 0) {
            execlp("lldb", "lldb", "-s", cmd_path, (char *)NULL);
            _exit(127);
        }
        if (child < 0) {
            fprintf(stderr, "bestassert: failed to fork for lldb\n");
            goto done;
        }
        int status = 0;
        waitpid(child, &status, 0);
        if (WIFEXITED(status) && WEXITSTATUS(status) == 127)
            fprintf(stderr, "bestassert: lldb not found in PATH\n");
    }
#endif

done:
    ba_unlink(py_path);
    ba_unlink(cmd_path);
}

static bestassert_action_t ba_show_menu(int allow_continue, int allow_ignore_always)
{

    printf("\n" BA_BOLD "Actions:" BA_RESET "\n");
    printf("  " BA_GREEN   "[d]" BA_RESET " Open in debugger\n");
    if (allow_continue)
        printf("  " BA_YELLOW  "[c]" BA_RESET " Continue (ignore this occurrence)\n");
    if (allow_ignore_always)
        printf("  " BA_MAGENTA "[a]" BA_RESET " Ignore (this and all subsequent)\n");
    printf("  " BA_RED     "[q]" BA_RESET " Quit program\n");
    printf(BA_BOLD "> " BA_RESET);
    fflush(stdout);

    int ch;
    while ((ch = getchar()) != EOF) {
        if (ch == '\n' || ch == '\r') continue;
        if (ch == 'd' || ch == 'D') return BESTASSERT_ACTION_DEBUGGER;
        if (ch == 'q' || ch == 'Q') return BESTASSERT_ACTION_TERMINATE;
        if (allow_continue && (ch == 'c' || ch == 'C'))
            return BESTASSERT_ACTION_CONTINUE;
        if (allow_ignore_always && (ch == 'a' || ch == 'A'))
            return BESTASSERT_ACTION_IGNORE_ALWAYS;
        printf(BA_BOLD "> " BA_RESET);
        fflush(stdout);
    }
    return BESTASSERT_ACTION_TERMINATE;
}

char ba_details[32 * 1024];
char ba_sys_err[2048] = {0};
#ifdef _WIN32
char ba_win_err[1024] = {0};
#endif

bestassert_action_t bestassert_handle(
    const char *file, int line, const char *function,
    const char *expr, int count, const char *signal_name, int is_fatal, int is_assert)
{
    int saved_errno = errno;
#ifdef _WIN32
    DWORD win_last_err = GetLastError();
#endif
    
    ba_lock_ui();

#ifdef _WIN32
    static int color_init_done = 0;
    if (!color_init_done) {
        color_init_done = 1;
        HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
        if (h && h != INVALID_HANDLE_VALUE) {
            DWORD mode = 0;
            if (GetConsoleMode(h, &mode))
                SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
#endif

    size_t off = 0;

    if (saved_errno != 0) {
        off += snprintf(ba_sys_err + off, sizeof(ba_sys_err) - off, 
            "  " BA_BOLD "Errno   " BA_RESET ": %d (%s)\n", 
            saved_errno, strerror(saved_errno));
    }

#ifdef _WIN32
    if (win_last_err != 0 && off < sizeof(ba_sys_err)) {
        DWORD len = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, win_last_err, MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), ba_win_err, sizeof(ba_win_err), NULL);
        while (len > 0 && (ba_win_err[len - 1] == '\r' || ba_win_err[len - 1] == '\n' || ba_win_err[len - 1] == '.')) {
            ba_win_err[--len] = '\0';
        }
        for (DWORD i = 0; i < len; ++i) {
            if (ba_win_err[i] == '\r' || ba_win_err[i] == '\n')
                ba_win_err[i] = ' ';
        }
        off += snprintf(ba_sys_err + off, sizeof(ba_sys_err) - off, 
            "  " BA_BOLD "WinError" BA_RESET ": %lu (0x%08lX%s%s)\n", 
            (unsigned long)win_last_err, (unsigned long)win_last_err, len > 0 ? ": " : "", ba_win_err);
    }
#endif

    if (signal_name) {
        snprintf(ba_details, sizeof(ba_details),
            "  " BA_BOLD "Signal  " BA_RESET ": " BA_RED "%s" BA_RESET "\n"
            "  " BA_BOLD "At      " BA_RESET ": " BA_CYAN "%s:%d" BA_RESET "\n"
            "  " BA_BOLD "Context " BA_RESET ": %s\n"
            "%s",
            signal_name, file, line, function, ba_sys_err);
    } else {
        snprintf(ba_details, sizeof(ba_details),
            "  " BA_BOLD "Expr    " BA_RESET ": " BA_YELLOW "%s" BA_RESET "\n"
            "  " BA_BOLD "At      " BA_RESET ": " BA_CYAN "%s:%d" BA_RESET "\n"
            "  " BA_BOLD "Function" BA_RESET ": %s\n"
            "  " BA_BOLD "Count   " BA_RESET ": " BA_MAGENTA "%d" BA_RESET " time(s)\n"
            "%s",
            expr, file, line, function, count, ba_sys_err);
    }

    printf("\n");
    printf(BA_RED "========================================================================================\n" BA_RESET);
    printf(BA_RED "                               %s\n" BA_RESET, signal_name ? "< < signal caught > >" : "< < assertion occurred > >");
    printf(BA_RED "========================================================================================\n" BA_RESET);
    if (ba_details[0]) {
        printf("%s", ba_details);
        printf(BA_RED "========================================================================================\n" BA_RESET);
    }
    ba_lldb_print_backtrace(is_assert);
    printf(BA_RED "========================================================================================\n" BA_RESET);
    
    int allow_continue      = !is_fatal;
    int allow_ignore_always = !is_fatal;

    bestassert_action_t act;

    while (true) {
        act = ba_show_menu(allow_continue, allow_ignore_always);
        if (act == BESTASSERT_ACTION_DEBUGGER) {
            ba_launch_debugger(is_assert);
            // reset text to not show it again
            printf(BA_RED "========================================================================================\n" BA_RESET);
        } else {
            break;
        }
    }

    if (act == BESTASSERT_ACTION_TERMINATE) {
        puts("Terminating...");
    }

    ba_unlock_ui();
    return act;
}

#ifndef BESTASSERT_NO_SIGNAL_HANDLERS

#ifdef _WIN32

#define BA_EMERGENCY_STACK_SIZE (256 * 1024)
#define BA_BOOT_STACK_SIZE      (16 * 1024)

typedef struct {
    volatile LONG  active_handlers;
    volatile DWORD owner_tid;
} ba_shared_state_t;

static void               *ba_veh_handle        = NULL;
static volatile LONG       ba_ignore_exceptions = 0;
static HANDLE              ba_shmem_handle        = NULL;
static ba_shared_state_t  *ba_shmem_view          = NULL;
static HANDLE              ba_ui_mutex          = NULL;

static uint8_t            *ba_boot_stack_base   = NULL;
static uint8_t            *ba_boot_stack_top    = NULL;
volatile LONG              ba_boot_in_use       = 0;

__attribute__((used))
static uint8_t *ba_alloc_extra_stack(void)
{
    return (uint8_t *)VirtualAlloc(
        NULL, BA_EMERGENCY_STACK_SIZE,
        MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
}

__attribute__((used))
static void ba_free_extra_stack(uint8_t *base)
{
    if (base) {
        VirtualFree(base, 0, MEM_RELEASE);
    }
}

__attribute__((noinline))
static void ba_lock_ui(void)
{
    if (!ba_ui_mutex) {
        char mtx_name[64];
        snprintf(mtx_name, sizeof(mtx_name), "Local\\bestassert_ui_%lu", (unsigned long)GetCurrentProcessId());
        HANDLE h = CreateMutexA(NULL, FALSE, mtx_name);
        if (h) {
            if (InterlockedCompareExchangePointer((PVOID *)&ba_ui_mutex, h, NULL) != NULL) {
                CloseHandle(h);
            }
        }
    }
    if (ba_ui_mutex) {
        WaitForSingleObject(ba_ui_mutex, INFINITE);
    }
}

static void ba_unlock_ui(void)
{
    if (ba_ui_mutex) {
        ReleaseMutex(ba_ui_mutex);
    }
}

static int ba_is_stack_overflow_av(EXCEPTION_RECORD *er)
{
    if (er->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || er->NumberParameters < 2) {
        return 0;
    }
    uintptr_t fault_addr = (uintptr_t)er->ExceptionInformation[1];
    if (fault_addr == 0) {
        return 0;
    }
    uintptr_t dealloc = *(uintptr_t *)((uint8_t *)NtCurrentTeb() + 0x1478);
    if (dealloc != 0 && fault_addr >= (dealloc - 0x10000) && fault_addr < (dealloc + 0x4000)) {
        return 1;
    }
    return 0;
}

static int ba_is_fatal_win_exception(DWORD code)
{
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
        case EXCEPTION_BREAKPOINT:
        case EXCEPTION_DATATYPE_MISALIGNMENT:
        case EXCEPTION_FLT_DIVIDE_BY_ZERO:
        case EXCEPTION_FLT_OVERFLOW:
        case EXCEPTION_FLT_UNDERFLOW:
        case EXCEPTION_ILLEGAL_INSTRUCTION:
        case EXCEPTION_IN_PAGE_ERROR:
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
        case EXCEPTION_INT_OVERFLOW:
        case EXCEPTION_PRIV_INSTRUCTION:
        case EXCEPTION_STACK_OVERFLOW:
        case 0xC0000374:
            return 1;
        default:
            return 0;
    }
}

static void ba_copy_str(char *buf, size_t size, const char *src)
{
    if (size == 0) return;
    size_t len = strlen(src);
    if (len >= size) len = size - 1;
    memcpy(buf, src, len);
    buf[len] = '\0';
}

static void ba_format_win_exception(EXCEPTION_RECORD *er, char *buf, size_t size)
{
    DWORD code = er->ExceptionCode;
    if (code == EXCEPTION_STACK_OVERFLOW || ba_is_stack_overflow_av(er)) {
        ba_copy_str(buf, size, "Stack overflow");
        return;
    }

    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION: {
            const char *op = "access";
            if (er->NumberParameters >= 2) {
                if (er->ExceptionInformation[0] == 0)      op = "read";
                else if (er->ExceptionInformation[0] == 1) op = "write";
                else if (er->ExceptionInformation[0] == 8) op = "execute";
                snprintf(buf, size, "Access violation (%s at 0x%p)", op, (void *)er->ExceptionInformation[1]);
                return;
            }
            snprintf(buf, size, "Access violation (0x%08lX)", (unsigned long)code);
            return;
        }
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: ba_copy_str(buf, size, "Array bounds exceeded"); return;
        case EXCEPTION_BREAKPOINT:            ba_copy_str(buf, size, "Breakpoint"); return;
        case EXCEPTION_DATATYPE_MISALIGNMENT: ba_copy_str(buf, size, "Datatype misalignment"); return;
        case EXCEPTION_FLT_DIVIDE_BY_ZERO:    ba_copy_str(buf, size, "Float divide by zero"); return;
        case EXCEPTION_FLT_OVERFLOW:          ba_copy_str(buf, size, "Float overflow"); return;
        case EXCEPTION_FLT_UNDERFLOW:         ba_copy_str(buf, size, "Float underflow"); return;
        case EXCEPTION_ILLEGAL_INSTRUCTION:   ba_copy_str(buf, size, "Illegal instruction"); return;
        case EXCEPTION_IN_PAGE_ERROR:         ba_copy_str(buf, size, "In-page I/O error"); return;
        case EXCEPTION_INT_DIVIDE_BY_ZERO:    ba_copy_str(buf, size, "Integer divide by zero"); return;
        case EXCEPTION_INT_OVERFLOW:          ba_copy_str(buf, size, "Integer overflow"); return;
        case EXCEPTION_PRIV_INSTRUCTION:      ba_copy_str(buf, size, "Privileged instruction"); return;
        case 0xC0000374:                      ba_copy_str(buf, size, "Heap corruption"); return;
        default:
            snprintf(buf, size, "WinExc 0x%08lX", (unsigned long)code);
            return;
    }
}

__attribute__((used, force_align_arg_pointer))
static LONG WINAPI ba_win_veh_c_handler(EXCEPTION_POINTERS *ei)
{
    DWORD code = ei->ExceptionRecord->ExceptionCode;

    if (ba_ignore_exceptions || !ba_is_fatal_win_exception(code)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    DWORD tid = GetCurrentThreadId();
    if (ba_shmem_view && (DWORD)InterlockedCompareExchange((volatile LONG *)&ba_shmem_view->owner_tid, (LONG)tid, 0) != 0) {
        if (ba_shmem_view->owner_tid == tid) {
            return EXCEPTION_CONTINUE_SEARCH;
        }
    }

    if (ba_shmem_view) {
        InterlockedExchange((volatile LONG *)&ba_shmem_view->owner_tid, (LONG)tid);
    }

    char name[128];
    ba_format_win_exception(ei->ExceptionRecord, name, sizeof(name));

    bestassert_action_t act = bestassert_handle(
        "<crash>", 0, "<unhandled exception>",
        NULL, 1, name, 1, 0);

    if (ba_shmem_view) {
        InterlockedExchange((volatile LONG *)&ba_shmem_view->owner_tid, 0);
    }

    switch (act) {
        case BESTASSERT_ACTION_CONTINUE:
            return EXCEPTION_CONTINUE_EXECUTION;

        case BESTASSERT_ACTION_DEBUGGER:
            if (IsDebuggerPresent()) {
                __debugbreak();
            }
            return EXCEPTION_CONTINUE_EXECUTION;

        case BESTASSERT_ACTION_IGNORE_ALWAYS:
            InterlockedExchange(&ba_ignore_exceptions, 1);
            if (ba_veh_handle) {
                RemoveVectoredExceptionHandler(ba_veh_handle);
                ba_veh_handle = NULL;
            }
            return EXCEPTION_CONTINUE_SEARCH;

        case BESTASSERT_ACTION_TERMINATE:
        default:
            TerminateProcess(GetCurrentProcess(), 3);
            return EXCEPTION_CONTINUE_SEARCH;
    }
}


__attribute__((used))
static void ba_win_post_handler(DWORD code, LONG veh_res)
{
    if ((code == EXCEPTION_STACK_OVERFLOW || code == EXCEPTION_ACCESS_VIOLATION) &&
        veh_res == EXCEPTION_CONTINUE_EXECUTION)
    {
        _resetstkoflw();
    }
}

__attribute__((naked))
static LONG WINAPI ba_win_veh_trampoline(EXCEPTION_POINTERS *ei)
{
    __asm__ __volatile__ (
        ".intel_syntax noprefix\n\t"
        "mov rax, [rcx]\n\t"
        "mov edx, [rax]\n\t"

        "cmp edx, 0xC00000FD\n\t"
        "je 2f\n\t"

        "cmp edx, 0xC0000005\n\t"
        "jne 1f\n\t"

        "mov r8, gs:[0x1478]\n\t"
        "test r8, r8\n\t"
        "jz 1f\n\t"
        "lea r9, [r8 + 0x4000]\n\t"
        "cmp rsp, r9\n\t"
        "jb 2f\n\t"

        "cmp dword ptr [rax + 0x18], 2\n\t"
        "jb 1f\n\t"
        "mov r10, [rax + 0x20]\n\t"
        "test r10, r10\n\t"
        "jz 1f\n\t"
        "cmp r10, r9\n\t"
        "jae 1f\n\t"
        "sub r8, 0x10000\n\t"
        "cmp r10, r8\n\t"
        "jae 2f\n\t"

        "1:\n\t"
        "jmp ba_win_veh_c_handler\n\t"

        "2:\n\t"
        "mov rax, [rip + ba_boot_stack_top]\n\t"
        "test rax, rax\n\t"
        "jz 1b\n\t"

        "push rbx\n\t"
        "push rsi\n\t"
        "push rdi\n\t"
        "push r12\n\t"
        "push r13\n\t"
        "push r14\n\t"
        "push r15\n\t"

        "mov rbx, rsp\n\t"
        "mov rsi, gs:[0x08]\n\t"
        "mov rdi, gs:[0x10]\n\t"
        "mov r13, gs:[0x1478]\n\t"
        "mov r12d, edx\n\t"
        "mov r14, rcx\n\t"

        "31:\n\t"
        "xor eax, eax\n\t"
        "mov edx, 1\n\t"
        "lock cmpxchg [rip + ba_boot_in_use], edx\n\t"
        "jz 32f\n\t"
        "pause\n\t"
        "jmp 31b\n\t"

        "32:\n\t"
        "mov r8, [rip + ba_boot_stack_base]\n\t"
        "mov rax, [rip + ba_boot_stack_top]\n\t"
        "mov gs:[0x08], rax\n\t"
        "mov gs:[0x10], r8\n\t"
        "mov gs:[0x1478], r8\n\t"
        "mov rsp, rax\n\t"
        "and rsp, -16\n\t"
        "sub rsp, 0x28\n\t"
        "call ba_alloc_extra_stack\n\t"
        "mov rsp, rbx\n\t"
        "mov gs:[0x08], rsi\n\t"
        "mov gs:[0x10], rdi\n\t"
        "mov gs:[0x1478], r13\n\t"
        "mov dword ptr [rip + ba_boot_in_use], 0\n\t"

        "test rax, rax\n\t"
        "jz 6f\n\t"
        "mov r15, rax\n\t"
        "lea rax, [r15 + 0x40000]\n\t"

        "mov gs:[0x08], rax\n\t"
        "mov gs:[0x10], r15\n\t"
        "mov gs:[0x1478], r15\n\t"

        "mov rsp, rax\n\t"
        "and rsp, -16\n\t"
        "sub rsp, 0x28\n\t"
        "mov rcx, r14\n\t"
        "xor eax, eax\n\t"
        "call ba_win_veh_c_handler\n\t"

        "mov rsp, rbx\n\t"
        "mov gs:[0x08], rsi\n\t"
        "mov gs:[0x10], rdi\n\t"
        "mov gs:[0x1478], r13\n\t"
        "mov r14, rax\n\t"

        "5:\n\t"
        "xor eax, eax\n\t"
        "mov edx, 1\n\t"
        "lock cmpxchg [rip + ba_boot_in_use], edx\n\t"
        "jz 51f\n\t"
        "pause\n\t"
        "jmp 5b\n\t"

        "51:\n\t"
        "mov r8, [rip + ba_boot_stack_base]\n\t"
        "mov rax, [rip + ba_boot_stack_top]\n\t"
        "mov gs:[0x08], rax\n\t"
        "mov gs:[0x10], r8\n\t"
        "mov gs:[0x1478], r8\n\t"
        "mov rsp, rax\n\t"
        "and rsp, -16\n\t"
        "sub rsp, 0x28\n\t"
        "mov rcx, r15\n\t"
        "call ba_free_extra_stack\n\t"
        "mov rsp, rbx\n\t"
        "mov gs:[0x08], rsi\n\t"
        "mov gs:[0x10], rdi\n\t"
        "mov gs:[0x1478], r13\n\t"
        "mov dword ptr [rip + ba_boot_in_use], 0\n\t"

        "mov ecx, r12d\n\t"
        "mov edx, r14d\n\t"
        "sub rsp, 0x28\n\t"
        "call ba_win_post_handler\n\t"
        "add rsp, 0x28\n\t"
        "mov rax, r14\n\t"

        "pop r15\n\t"
        "pop r14\n\t"
        "pop r13\n\t"
        "pop r12\n\t"
        "pop rdi\n\t"
        "pop rsi\n\t"
        "pop rbx\n\t"
        "ret\n\t"

        "6:\n\t"
        "mov rcx, r14\n\t"
        "pop r15\n\t"
        "pop r14\n\t"
        "pop r13\n\t"
        "pop r12\n\t"
        "pop rdi\n\t"
        "pop rsi\n\t"
        "pop rbx\n\t"
        "jmp 1b\n\t"
        ".att_syntax prefix\n\t"
    );
}

__attribute__((constructor)) static void ba_signal_init_ctor(void)
{
    if (ba_veh_handle) {
        return;
    }

    DWORD pid = GetCurrentProcessId();

    char shm_name[64];
    snprintf(shm_name, sizeof(shm_name), "Local\\bestassert_shm_%lu", (unsigned long)pid);

    HANDLE hMap = CreateFileMappingA(
        INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE,
        0, sizeof(ba_shared_state_t), shm_name);

    if (hMap) {
        ba_shared_state_t *view = (ba_shared_state_t *)MapViewOfFile(
            hMap, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(ba_shared_state_t));
        if (view) {
            ba_shmem_handle = hMap;
            ba_shmem_view     = view;
            InterlockedIncrement(&ba_shmem_view->active_handlers);
        } else {
            CloseHandle(hMap);
        }
    }

    if (!ba_boot_stack_base) {
        uint8_t *mem = (uint8_t *)VirtualAlloc(
            NULL, BA_BOOT_STACK_SIZE,
            MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (mem) {
            ba_boot_stack_base = mem;
            ba_boot_stack_top  = (uint8_t *)(((uintptr_t)mem + BA_BOOT_STACK_SIZE) & ~(uintptr_t)0xF);
        }
    }

    ba_veh_handle = AddVectoredExceptionHandler(1, ba_win_veh_trampoline);
}

__attribute__((destructor)) static void ba_signal_fini_dtor(void)
{
    if (ba_veh_handle) {
        RemoveVectoredExceptionHandler(ba_veh_handle);
        ba_veh_handle = NULL;
    }
    if (ba_boot_stack_base) {
        VirtualFree(ba_boot_stack_base, 0, MEM_RELEASE);
        ba_boot_stack_base = NULL;
        ba_boot_stack_top  = NULL;
    }
    if (ba_ui_mutex) {
        CloseHandle(ba_ui_mutex);
        ba_ui_mutex = NULL;
    }
    if (ba_shmem_view) {
        InterlockedDecrement(&ba_shmem_view->active_handlers);
        UnmapViewOfFile(ba_shmem_view);
        ba_shmem_view = NULL;
    }
    if (ba_shmem_handle) {
        CloseHandle(ba_shmem_handle);
        ba_shmem_handle = NULL;
    }
}





#endif






#ifndef _WIN32

static mtx_t ba_lock;
static once_flag ba_lock_once = ONCE_FLAG_INIT;

static void ba_lock_init_fn(void) { 
    mtx_init(&ba_lock, mtx_plain); 
}

__attribute__((noinline)) 
void ba_lock_ui(void) {
    call_once(&ba_lock_once, ba_lock_init_fn); 
    mtx_lock(&ba_lock);
}
void ba_unlock_ui(void) {
    mtx_unlock(&ba_lock);
}

static void ba_posix_signal(int signum, siginfo_t *info, void *ctx)
{
    (void)info; (void)ctx;
    const char *name  = "SIG???";
    int         fatal = 0;
    switch (signum) {
        case SIGSEGV: name = "SIGSEGV"; fatal = 1; break;
        case SIGFPE:  name = "SIGFPE";  fatal = 1; break;
        case SIGBUS:  name = "SIGBUS";  fatal = 1; break;
        case SIGILL:  name = "SIGILL";  fatal = 1; break;
        case SIGABRT: name = "SIGABRT"; fatal = 1; break;
        case SIGINT:  name = "SIGINT";  fatal = 0; break;
        case SIGTERM: name = "SIGTERM"; fatal = 0; break;
        case SIGHUP:  name = "SIGHUP";  fatal = 0; break;
    }
    bestassert_action_t act = bestassert_handle(
        "<signal>", signum, "<signal handler>",
        NULL, 1, name, fatal, 0);
    if (act == BESTASSERT_ACTION_IGNORE_ALWAYS) {
        struct sigaction ign;
        memset(&ign, 0, sizeof(ign));
        ign.sa_handler = SIG_IGN;
        sigaction(signum, &ign, NULL);
        return;
    }
    if (act == BESTASSERT_ACTION_TERMINATE) _exit(3);
}

__attribute__((constructor)) static void ba_signal_init_ctor(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = ba_posix_signal;
    sigfillset(&sa.sa_mask);
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGFPE,  &sa, NULL);
    sigaction(SIGBUS,  &sa, NULL);
    sigaction(SIGILL,  &sa, NULL);
    sigaction(SIGABRT, &sa, NULL);
    sigaction(SIGINT,  &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP,  &sa, NULL);
}

#endif

#endif // BESTASSERT_NO_SIGNAL_HANDLERS

#undef BA_TEMP_BUF
#undef BA_RED
#undef BA_GREEN
#undef BA_YELLOW
#undef BA_MAGENTA
#undef BA_CYAN
#undef BA_BOLD
#undef BA_RESET

#endif // BESTASSERT_IMPLEMENTATION
#endif // BESTASSERT_H
