#include "content.h"

#include <cstddef>

namespace codam {

// ============================================================================
//  Category / tool vocabulary
// ============================================================================

const char *categoryTag(int c) {
	switch (c) {
		case CAT_MEM: return "[MEM]";
		case CAT_RUN: return "[RUN]";
		case CAT_SYS: return "[SYS]";
	}
	return "[???]";
}

// Never colour alone. (spec 9)  Each category owns a shape as well as a tag.
const char *categoryGlyph(int c) {
	switch (c) {
		case CAT_MEM: return "\xE2\x97\x86"; // diamond
		case CAT_RUN: return "\xE2\x96\xB2"; // triangle
		case CAT_SYS: return "\xE2\x97\x8F"; // circle
	}
	return "?";
}

const char *categoryName(int c) {
	switch (c) {
		case CAT_MEM: return "Memory";
		case CAT_RUN: return "Runtime";
		case CAT_SYS: return "Systems";
	}
	return "Unknown";
}

// The plain label is not decoration.  A non-programmer plays this game by
// matching the everyday words in a symptom to the everyday words on a button,
// so the two vocabularies are written as one set. (spec 4, spec 5)
//   memory / space / give back   -> valgrind
//   the code / the answer / step -> gdb
//   the machine / files / outside-> strace
static const ToolDefinition kTools[TOOL_COUNT] = {
	{"valgrind", "Check memory",
	 "Watches what the program borrows and whether it gives it back. Whichever "
	 "bug you aim at, it also says whether the other one is Memory."},
	{"gdb", "Step through the code",
	 "Stops the program mid-thought and asks it what it thinks it is doing."},
	{"strace", "Watch the machine",
	 "Listens to every request the program makes of the computer itself."},
};

const char *toolCommand(int t) { return kTools[t].command; }
const char *toolLabel(int t)   { return kTools[t].label; }
const char *toolTooltip(int t) { return kTools[t].tooltip; }

// ============================================================================
//  Wrong-command output must be real. (spec 4)
//  A student reads these as flavour; a non-programmer reads them as
//  "not this one".  The plain-language elimination line is added by the
//  engine underneath, so the block itself stays honest.
// ============================================================================

static const char *kValgrindClean[] = {
	"==4242== Memcheck, a memory error detector\n"
	"==4242== HEAP SUMMARY:\n"
	"==4242==     in use at exit: 0 bytes in 0 blocks\n"
	"==4242== All heap blocks were freed -- no leaks are possible\n"
	"==4242== ERROR SUMMARY: 0 errors from 0 contexts (suppressed: 0 from 0)",

	"==4242== HEAP SUMMARY:\n"
	"==4242==     in use at exit: 0 bytes in 0 blocks\n"
	"==4242==   total heap usage: 12 allocs, 12 frees, 2,096 bytes allocated\n"
	"==4242== All heap blocks were freed -- no leaks are possible",

	"==4242== Memcheck, a memory error detector\n"
	"==4242== Command: ./a.out\n"
	"==4242== \n"
	"==4242== ERROR SUMMARY: 0 errors from 0 contexts (suppressed: 0 from 0)",
};

static const char *kGdbClean[] = {
	"(gdb) run\n"
	"[Inferior 1 (process 4242) exited normally]\n"
	"(gdb) backtrace\n"
	"No stack.",

	"(gdb) run\n"
	"[Inferior 1 (process 4242) exited normally]\n"
	"(gdb) info locals\n"
	"No frame selected.",

	"(gdb) break main\n"
	"Breakpoint 1 at 0x1189: file main.c, line 7.\n"
	"(gdb) run\n"
	"Breakpoint 1, main () at main.c:7\n"
	"(gdb) continue\n"
	"[Inferior 1 (process 4242) exited normally]",
};

static const char *kStraceClean[] = {
	"execve(\"./a.out\", [\"./a.out\"], 0x7ffd1a2b /* 41 vars */) = 0\n"
	"brk(NULL)                               = 0x5591f2a01000\n"
	"write(1, \"output\\n\", 7)                 = 7\n"
	"exit_group(0)                           = ?\n"
	"+++ exited with 0 +++",

	"openat(AT_FDCWD, \"input.txt\", O_RDONLY) = 3\n"
	"read(3, \"the quick brown fox\\n\", 4096)  = 20\n"
	"close(3)                                = 0\n"
	"+++ exited with 0 +++",

	"execve(\"./a.out\", [\"./a.out\"], 0x7ffd1a2b /* 41 vars */) = 0\n"
	"write(1, \"...\", 3)                      = 3\n"
	"exit_group(0)                           = ?\n"
	"+++ exited with 0 +++",
};

const char *toolCleanOutput(int tool, int variant) {
	switch (tool) {
		case TOOL_VALGRIND: return kValgrindClean[variant % 3];
		case TOOL_GDB:      return kGdbClean[variant % 3];
		case TOOL_STRACE:   return kStraceClean[variant % 3];
	}
	return "";
}

int toolCleanVariants(int) { return 3; }

// ============================================================================
//  Project voices. (spec 6)  Symptom lines, error output and evaluator
//  dialogue do the work sprites would have done.
// ============================================================================

static const char *kLibftMiss[] = {
	"libft: no.",
	"libft: that is not it.",
	"libft: still broken.",
};

static const char *kGnlMiss[] = {
	"get_next_line: i had it, i had the whole line right here in the buffer and",
	"get_next_line: no wait that was the last call, or the one before, i lose track of which",
	"get_next_line: fine. fine. i will read it again from the start, i will just read the whole",
};

static const char *kPrintfMiss[] = {
	"ft_printf: I conform to the specification. The specification does not mention that.",
	"ft_printf: Everything I printed, I was asked to print. Precisely.",
	"ft_printf: You are looking in the wrong conversion. I would know.",
};

static const char *kB2brMiss[] = {
	"born2beroot: it's a virtual machine. what do you want from me.",
	"born2beroot: check the cron job. it's always the cron job. it isn't the cron job.",
	"born2beroot: i have been up for 412 days. i am not the problem.",
};

const char *voiceOnMiss(Voice v, int variant) {
	switch (v) {
		case VOICE_LIBFT:  return kLibftMiss[variant % 3];
		case VOICE_GNL:    return kGnlMiss[variant % 3];
		case VOICE_PRINTF: return kPrintfMiss[variant % 3];
		case VOICE_B2BR:   return kB2brMiss[variant % 3];
	}
	return "";
}

int voiceMissVariants(Voice) { return 3; }

const char *voiceOnHit(Voice v) {
	switch (v) {
		case VOICE_LIBFT:  return "libft: hm.";
		case VOICE_GNL:    return "get_next_line: oh. oh that would explain the";
		case VOICE_PRINTF: return "ft_printf: ...that is an unflattering observation.";
		case VOICE_B2BR:   return "born2beroot: huh. that log line is new.";
	}
	return "";
}

const char *voiceOnFix(Voice v) {
	switch (v) {
		case VOICE_LIBFT:  return "libft: fine.";
		case VOICE_GNL:    return "get_next_line: thank you i can see the end of the file from here now i can see the";
		case VOICE_PRINTF: return "ft_printf: Corrected. I was always going to be correct eventually.";
		case VOICE_B2BR:   return "born2beroot: yeah alright. that was me.";
	}
	return "";
}

// ============================================================================
//  The bugs.  Data, not control flow. (spec 1)
//
//  READ_PLAIN     -> the symptom uses the same everyday words as a button.
//                    Anyone maps it.  Costs nobody a day.
//  READ_TECHNICAL -> a programmer maps it on sight; everyone else pays a day
//                    to find out.  This is the whole soft advantage. (spec 5)
//  READ_AMBIGUOUS -> honestly fits two categories.  Costs everyone, including
//                    the programmer, and is where run-to-run variance lives.
//
//  Balance of tiers is a tuned number, not an accident -- see TUNING.md.
//
//  The need and spread written on a bug are not its own: they go into the
//  project's deck and every run deals them out again (Game::dealTraits).
//
//  Two bugs per project end each initializer with `, 0, 2`: the
//  first 0 leaves baseNeed at the milestone default, the 2 makes them
//  spread twice as fast as the default rate -- one turn of neglect
//  already maxes them out, instead of two.  A "fast" escalator and a
//  "slow" one now read as genuinely different threats, not just present
//  vs absent -- see GAME_DESIGN_AUDIT.md, trait 1.
// ============================================================================

static const BugDefinition kBugs[] = {

// ---------------------------------------------------------------- Libft ----
{"libft_split_leak", CAT_MEM, READ_PLAIN, CAT_MEM, true,
 "It borrows memory to build the array and never gives any of it back.",
 "==4242== 48 bytes in 3 blocks are definitely lost in loss record 1 of 1\n"
 "==4242==    at 0x4848899: malloc (vg_replace_malloc.c:381)\n"
 "==4242==    by 0x1092A6: ft_split (ft_split.c:61)\n"
 "==4242==    by 0x1093F1: main (main.c:9)\n"
 "==4242== LEAK SUMMARY: definitely lost: 48 bytes in 3 blocks",
 "ft_split now frees the half-built array when the last malloc fails."},

{"libft_strlcpy_overrun", CAT_MEM, READ_TECHNICAL, CAT_MEM, false,
 "One test in a hundred fails, and only when the string exactly fills the buffer.",
 "==4242== Invalid write of size 1\n"
 "==4242==    at 0x1091B4: ft_strlcpy (ft_strlcpy.c:24)\n"
 "==4242==  Address 0x4a8c045 is 0 bytes after a block of size 5 alloc'd\n"
 "==4242==    at 0x4848899: malloc (vg_replace_malloc.c:381)",
 "The terminator lands inside the buffer now, not just past it.", 3},

{"libft_use_after_free", CAT_MEM, READ_AMBIGUOUS, CAT_RUN, true,
 "It crashes on the third call. Never the first two.",
 "==4242== Invalid read of size 8\n"
 "==4242==    at 0x1092E0: ft_lstsize (ft_lstsize.c:17)\n"
 "==4242==  Address 0x4a8c040 is 0 bytes inside a block of size 16 free'd\n"
 "==4242==    at 0x484B27F: free (vg_replace_malloc.c:872)\n"
 "==4242==    by 0x1092B1: ft_lstdelone (ft_lstdelone.c:20)",
 "ft_lstdelone stops handing back a pointer it already gave away.", 0, 2},

{"libft_lst_recursion", CAT_RUN, READ_PLAIN, CAT_RUN, false,
 "One step in the code calls itself again and again, and never stops.",
 "(gdb) run\n"
 "Program received signal SIGSEGV, Segmentation fault.\n"
 "0x0000555555555199 in ft_lstclear (lst=0x7ffff7a01000, del=0x555555555180)\n"
 "22          ft_lstclear(&(*lst)->next, del);\n"
 "(gdb) backtrace\n"
 "#131067 0x0000555555555199 in ft_lstclear ()\n"
 "#131068 0x0000555555555199 in ft_lstclear ()\n"
 "(More stack frames follow...)",
 "ft_lstclear walks the list now instead of falling down it."},

{"libft_atoi_sign", CAT_RUN, READ_TECHNICAL, CAT_RUN, false,
 "ft_atoi(\"-42\") returns 42. The sign is parsed, then dropped.",
 "(gdb) break ft_atoi\n"
 "Breakpoint 1, ft_atoi (str=0x555555556004 \"-42\") at ft_atoi.c:19\n"
 "19          while (*str == '-' || *str == '+')\n"
 "(gdb) next\n"
 "(gdb) print sign\n"
 "$1 = 1\n"
 "(gdb) print *str\n"
 "$2 = 52 '4'",
 "The sign is read once and kept, instead of being read and dropped."},

{"libft_fd_leak", CAT_SYS, READ_AMBIGUOUS, CAT_MEM, false,
 "It works on its own. It fails the moment anything else has run first.",
 "openat(AT_FDCWD, \"out.txt\", O_WRONLY|O_CREAT, 0644) = 3\n"
 "openat(AT_FDCWD, \"out.txt\", O_WRONLY|O_CREAT, 0644) = 4\n"
 "openat(AT_FDCWD, \"out.txt\", O_WRONLY|O_CREAT, 0644) = 5\n"
 "...\n"
 "openat(AT_FDCWD, \"out.txt\", O_WRONLY|O_CREAT, 0644) = -1 EMFILE "
 "(Too many open files)",
 "Every file it opens, it now also closes."},

// -------------------------------------------------------- get_next_line ----
{"gnl_stash_leak", CAT_MEM, READ_PLAIN, CAT_MEM, true,
 "The leftovers from the previous line sit in memory and are never released.",
 "==4242== 8,192 bytes in 2 blocks are still reachable in loss record 2 of 2\n"
 "==4242==    at 0x4848899: malloc (vg_replace_malloc.c:381)\n"
 "==4242==    by 0x109311: get_next_line (get_next_line.c:44)\n"
 "==4242== LEAK SUMMARY: still reachable: 8,192 bytes in 2 blocks",
 "The stash is freed at end of file instead of being abandoned there."},

{"gnl_shared_stash", CAT_MEM, READ_AMBIGUOUS, CAT_SYS, false,
 "Reading two files at once, and the lines come out mixed together.",
 "==4242== Invalid read of size 1\n"
 "==4242==    at 0x1093A0: get_next_line (get_next_line.c:57)\n"
 "==4242==  Address 0x4a8d1c0 is 32 bytes inside a block of size 64 free'd\n"
 "==4242==  Block was alloc'd during the call for fd 3, freed during fd 4",
 "Each descriptor keeps its own stash instead of sharing one."},

{"gnl_last_line", CAT_RUN, READ_PLAIN, CAT_RUN, false,
 "The code drops the final line whenever the file does not end neatly.",
 "(gdb) break get_next_line\n"
 "Breakpoint 1, get_next_line (fd=3) at get_next_line.c:71\n"
 "71          if (!ft_strchr(stash, '\\n'))\n"
 "(gdb) print stash\n"
 "$1 = 0x4a8c0a0 \"the last line without a newline\"\n"
 "(gdb) next\n"
 "78              return (NULL);",
 "A leftover stash with no newline is returned instead of discarded."},

{"gnl_quadratic", CAT_RUN, READ_AMBIGUOUS, CAT_MEM, true,
 "Halfway through a large file it slows to a crawl, and then it stops.",
 "(gdb) run\n"
 "^C\n"
 "Program received signal SIGINT, Interrupt.\n"
 "0x0000555555555240 in ft_strjoin (s1=..., s2=...) at ft_strjoin.c:18\n"
 "(gdb) print i\n"
 "$1 = 1048576\n"
 "(gdb) print len\n"
 "$2 = 1048577",
 "The stash is trimmed each pass instead of being rejoined whole.", 0, 2},

{"gnl_read_return", CAT_SYS, READ_TECHNICAL, CAT_SYS, false,
 "With BUFFER_SIZE set to 1 it works. Set to 42 it loses characters.",
 "read(3, \"the quick brown fox jumps ov\", 42) = 28\n"
 "read(3, \"er the lazy dog\\n\", 42)         = 16\n"
 "read(3, \"\", 42)                          = 0\n"
 "+++ exited with 0 +++",
 "It uses however many bytes read actually returned, not however many it asked for.", 3},

{"gnl_reopen", CAT_SYS, READ_PLAIN, CAT_SYS, false,
 "It keeps asking the machine for a file it already has open.",
 "openat(AT_FDCWD, \"poem.txt\", O_RDONLY)  = 3\n"
 "read(3, \"line one\\n\", 4096)             = 9\n"
 "openat(AT_FDCWD, \"poem.txt\", O_RDONLY)  = 4\n"
 "read(4, \"line one\\n\", 4096)             = 9\n"
 "openat(AT_FDCWD, \"poem.txt\", O_RDONLY)  = 5",
 "The descriptor it was handed is the descriptor it uses."},

// ------------------------------------------------------------ ft_printf ----
{"printf_return_length", CAT_RUN, READ_PLAIN, CAT_RUN, false,
 "It prints the right thing, then reports the wrong number of characters.",
 "(gdb) break ft_printf\n"
 "Breakpoint 1, ft_printf (fmt=0x555555556004 \"%s!\\n\") at ft_printf.c:33\n"
 "(gdb) finish\n"
 "Value returned is $1 = 1\n"
 "(gdb) print count\n"
 "$2 = 1",
 "Every conversion adds what it wrote to the count, not one."},

{"printf_null_string", CAT_RUN, READ_AMBIGUOUS, CAT_MEM, false,
 "Given nothing to print, it dies instead of printing nothing.",
 "(gdb) run\n"
 "Program received signal SIGSEGV, Segmentation fault.\n"
 "0x00007ffff7e0a1c2 in ft_putstr (s=0x0) at ft_putstr.c:14\n"
 "14          while (s[i])\n"
 "(gdb) print s\n"
 "$1 = 0x0",
 "A null string prints as (null), the way the real one does.", 3},

{"printf_hex_zero", CAT_RUN, READ_PLAIN, CAT_RUN, false,
 "Ask the code to print a zero and it prints nothing at all.",
 "(gdb) break ft_puthex\n"
 "Breakpoint 1, ft_puthex (n=0, base=...) at ft_puthex.c:11\n"
 "11          while (n > 0)\n"
 "(gdb) print n\n"
 "$1 = 0\n"
 "(gdb) next\n"
 "17          return (count);",
 "The digit loop runs at least once, so zero has something to print."},

{"printf_arg_leak", CAT_MEM, READ_AMBIGUOUS, CAT_RUN, true,
 "After a few thousand calls it gets slower, and then it stops.",
 "==4242== 1,204,224 bytes in 37,632 blocks are definitely lost\n"
 "==4242==    at 0x4848899: malloc (vg_replace_malloc.c:381)\n"
 "==4242==    by 0x1094C0: ft_itoa (ft_itoa.c:52)\n"
 "==4242==    by 0x109588: ft_printf (ft_printf.c:61)",
 "The string ft_itoa builds is freed once it has been written."},

{"printf_short_write", CAT_SYS, READ_TECHNICAL, CAT_SYS, true,
 "Long output arrives cut short, but only when it goes into a pipe.",
 "write(1, \"aaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"..., 8192) = 4096\n"
 "write(1, \"\", 0)                          = 0\n"
 "exit_group(0)                           = ?\n"
 "+++ exited with 0 +++",
 "It writes the rest of the buffer instead of assuming it all went out.", 0, 2},

{"printf_unbuffered", CAT_SYS, READ_PLAIN, CAT_SYS, false,
 "It bothers the machine once for every single character it prints.",
 "write(1, \"H\", 1)                        = 1\n"
 "write(1, \"e\", 1)                        = 1\n"
 "write(1, \"l\", 1)                        = 1\n"
 "write(1, \"l\", 1)                        = 1\n"
 "write(1, \"o\", 1)                        = 1",
 "One write per conversion instead of one write per character."},

// -------------------------------------------------- Born2beroot (finale) ---
// Authored, deliberately not in milestone 1 -- see TUNING.md.
{"b2br_cron", CAT_SYS, READ_PLAIN, CAT_SYS, true,
 "The machine runs the monitoring script. Sometimes twice. Sometimes not at all.",
 "clock_nanosleep(CLOCK_REALTIME, 0, {tv_sec=600}, NULL) = 0\n"
 "execve(\"/usr/local/bin/monitoring.sh\", ...) = 0\n"
 "execve(\"/usr/local/bin/monitoring.sh\", ...) = 0",
 "One timer owns the script, instead of two disagreeing about it."},

{"b2br_ufw", CAT_SYS, READ_PLAIN, CAT_SYS, false,
 "The machine answers on that port from inside, and refuses from outside.",
 "socket(AF_INET, SOCK_STREAM, IPPROTO_IP) = 3\n"
 "bind(3, {sa_family=AF_INET, sin_port=htons(4242),\n"
 "     sin_addr=inet_addr(\"127.0.0.1\")}) = 0\n"
 "listen(3, 5)                            = 0",
 "It listens on the machine's address, not just on its own reflection."},

{"b2br_sudo_log", CAT_SYS, READ_TECHNICAL, CAT_SYS, false,
 "Every privileged command is recorded. In a file nobody is allowed to read.",
 "openat(AT_FDCWD, \"/var/log/sudo/sudo.log\", O_WRONLY|O_APPEND) = -1 EACCES\n"
 "     (Permission denied)\n"
 "write(2, \"sudo: unable to open log file\", 29) = 29",
 "The log directory belongs to the user that has to write in it."},
// ------------------------------------------- milestone 1, second set -------
// Appended after Born2beroot so that no earlier index moves.  The project
// screen tells the player what a project is mostly made of, so the bugs that
// are hard to read must follow the same mix: 3/2/1 in Libft, 2/2/2 in
// get_next_line, 1/3/2 in ft_printf (MEM/RUN/SYS).  A unit test checks it.

// ---------------------------------------------------------------- Libft ----
{"libft_strtrim_leak", CAT_MEM, READ_PLAIN, CAT_MEM, true,
 "Each time it trims a word, it borrows memory twice and gives back once.",
 "==4242== 6 bytes in 1 blocks are definitely lost in loss record 1 of 1\n"
 "==4242==    at 0x4848899: malloc (vg_replace_malloc.c:381)\n"
 "==4242==    by 0x10924D: ft_substr (ft_substr.c:24)\n"
 "==4242==    by 0x109388: ft_strtrim (ft_strtrim.c:31)\n"
 "==4242== LEAK SUMMARY: definitely lost: 6 bytes in 1 blocks",
 "The middle copy ft_strtrim made is freed before it returns."},

{"libft_substr_short", CAT_MEM, READ_PLAIN, CAT_MEM, false,
 "It borrows too little memory and writes one letter past the end of it.",
 "==4242== Invalid write of size 1\n"
 "==4242==    at 0x109262: ft_substr (ft_substr.c:29)\n"
 "==4242==  Address 0x4a8c045 is 0 bytes after a block of size 5 alloc'd\n"
 "==4242==    at 0x4848899: malloc (vg_replace_malloc.c:381)",
 "len + 1 now. The terminator has somewhere to live."},

{"libft_double_free", CAT_MEM, READ_AMBIGUOUS, CAT_RUN, true,
 "It crashes while tidying up, but only when the list has two or more items.",
 "==4242== Invalid free() / delete / delete[] / realloc()\n"
 "==4242==    at 0x484B27F: free (vg_replace_malloc.c:872)\n"
 "==4242==    by 0x109355: ft_lstclear (ft_lstclear.c:24)\n"
 "==4242==  Address 0x4a8c040 is 0 bytes inside a block of size 16 free'd\n"
 "==4242==    at 0x484B27F: free (vg_replace_malloc.c:872)",
 "Each node is released exactly once, and the next one is saved first.", 0, 2},

{"libft_strncmp_short", CAT_RUN, READ_PLAIN, CAT_RUN, false,
 "Ask the code to compare two different words and it answers: identical.",
 "(gdb) break ft_strncmp\n"
 "Breakpoint 1, ft_strncmp (s1=\"abc\", s2=\"abd\", n=3) at ft_strncmp.c:18\n"
 "18          while (s1[i] && s1[i] == s2[i] && i < n - 1)\n"
 "(gdb) finish\n"
 "Value returned is $1 = 0\n"
 "(gdb) print i\n"
 "$2 = 1",
 "The comparison stops at n characters, not one early."},

{"libft_itoa_zero", CAT_RUN, READ_TECHNICAL, CAT_RUN, false,
 "ft_itoa(0) returns an empty string: the digit loop never runs.",
 "(gdb) break ft_itoa\n"
 "Breakpoint 1, ft_itoa (n=0) at ft_itoa.c:34\n"
 "34          len = ft_digits(n);\n"
 "(gdb) next\n"
 "35          str = malloc(len + 1);\n"
 "(gdb) print len\n"
 "$1 = 0",
 "Zero has one digit. ft_digits agrees now."},

{"libft_dup_leak", CAT_SYS, READ_PLAIN, CAT_SYS, false,
 "It keeps asking the machine for new channels until the machine refuses.",
 "dup(1)                                  = 1021\n"
 "write(1021, \"line\\n\", 5)                = 5\n"
 "dup(1)                                  = 1022\n"
 "dup(1)                                  = 1023\n"
 "dup(1)                                  = -1 EMFILE (Too many open files)",
 "ft_putendl_fd writes to the descriptor it was given, not to a copy."},

// -------------------------------------------------------- get_next_line ----
{"gnl_error_leak", CAT_MEM, READ_PLAIN, CAT_MEM, true,
 "When a read goes wrong, the borrowed memory is never given back.",
 "==4242== 43 bytes in 1 blocks are definitely lost in loss record 1 of 1\n"
 "==4242==    at 0x4848899: malloc (vg_replace_malloc.c:381)\n"
 "==4242==    by 0x1092C4: get_next_line (get_next_line.c:38)\n"
 "==4242==    by 0x109455: main (main.c:14)\n"
 "==4242== LEAK SUMMARY: definitely lost: 43 bytes in 1 blocks",
 "Every early return frees the read buffer on its way out."},

{"gnl_stale_stash", CAT_MEM, READ_AMBIGUOUS, CAT_SYS, false,
 "Close one file, open another, and old text turns up in the new one.",
 "==4242== Invalid read of size 1\n"
 "==4242==    at 0x109372: get_next_line (get_next_line.c:52)\n"
 "==4242==  Address 0x4a8d0a0 is 0 bytes inside a block of size 17 free'd\n"
 "==4242==    at 0x484B27F: free (vg_replace_malloc.c:872)\n"
 "==4242==  Block was alloc'd for fd 3, read again after fd 3 was reopened",
 "The stash is set to NULL when it is freed, so nothing old survives."},

{"gnl_blank_line", CAT_RUN, READ_PLAIN, CAT_RUN, false,
 "The code treats a blank line as the end of the text and stops there.",
 "(gdb) break get_next_line.c:64\n"
 "Breakpoint 1, get_next_line (fd=3) at get_next_line.c:64\n"
 "64          if (line[0] == '\\n')\n"
 "(gdb) print line\n"
 "$1 = 0x4a8c0f0 \"\\n\"\n"
 "(gdb) next\n"
 "65              return (NULL);",
 "A line holding only a newline is returned like any other line."},

{"gnl_huge_buffer", CAT_RUN, READ_AMBIGUOUS, CAT_MEM, true,
 "Make BUFFER_SIZE enormous and it dies before reading a thing.",
 "(gdb) run\n"
 "Program received signal SIGSEGV, Segmentation fault.\n"
 "0x00005555555551d2 in get_next_line (fd=3) at get_next_line.c:41\n"
 "41          buf[0] = '\\0';\n"
 "(gdb) print sizeof(buf)\n"
 "$1 = 10000001",
 "The buffer comes from malloc, not from a stack that cannot hold it.", 0, 2},

{"gnl_eintr", CAT_SYS, READ_TECHNICAL, CAT_SYS, false,
 "A signal lands mid-read(), EINTR comes back, and it gives up on the fd.",
 "read(3, 0x5591f2a012a0, 42)             = ? ERESTARTSYS\n"
 "--- SIGALRM {si_signo=SIGALRM, si_code=SI_KERNEL} ---\n"
 "rt_sigreturn({mask=[]})                 = -1 EINTR (Interrupted system call)\n"
 "exit_group(1)                           = ?\n"
 "+++ exited with 1 +++",
 "An interrupted read is tried again instead of treated as the end.", 3},

{"gnl_closes_fd", CAT_SYS, READ_PLAIN, CAT_SYS, false,
 "It shuts a file it did not open, then the machine refuses the next read.",
 "read(3, \"line one\\n\", 4096)             = 9\n"
 "close(3)                                = 0\n"
 "read(3, 0x5591f2a012a0, 4096)           = -1 EBADF (Bad file descriptor)\n"
 "+++ exited with 1 +++",
 "Closing the descriptor is left to whoever opened it."},

// ------------------------------------------------------------ ft_printf ----
{"printf_percent", CAT_RUN, READ_PLAIN, CAT_RUN, false,
 "The code is asked for one percent sign and answers with two.",
 "(gdb) break ft_convert\n"
 "Breakpoint 1, ft_convert (c=37 '%', args=0x7fffffffe0a0) at ft_printf.c:21\n"
 "21          if (c == '%')\n"
 "(gdb) next\n"
 "22              count += ft_putchar('%');\n"
 "(gdb) next\n"
 "23          count += ft_putchar(c);",
 "%% prints once and moves on."},

{"printf_int_min", CAT_RUN, READ_AMBIGUOUS, CAT_MEM, false,
 "Hand it the smallest int there is and what comes out is garbage.",
 "(gdb) break ft_putnbr\n"
 "Breakpoint 1, ft_putnbr (n=-2147483648) at ft_putnbr.c:15\n"
 "15              n = -n;\n"
 "(gdb) next\n"
 "17          if (n > 9)\n"
 "(gdb) print n\n"
 "$1 = -2147483648",
 "The number is widened to long before its sign is flipped.", 3},

{"printf_unsigned_sign", CAT_RUN, READ_TECHNICAL, CAT_RUN, false,
 "%u with UINT_MAX prints -1: the argument is read as a signed int.",
 "(gdb) break ft_putunsigned\n"
 "Breakpoint 1, ft_putunsigned (n=-1) at ft_putunsigned.c:13\n"
 "13          if (n > 9)\n"
 "(gdb) ptype n\n"
 "type = int\n"
 "(gdb) print (unsigned int)n\n"
 "$1 = 4294967295",
 "%u takes an unsigned int, all the way down."},

{"printf_uninit", CAT_MEM, READ_PLAIN, CAT_MEM, true,
 "It prints whatever was left over in memory it never filled in.",
 "==4242== Conditional jump or move depends on uninitialised value(s)\n"
 "==4242==    at 0x109412: ft_printf (ft_printf.c:48)\n"
 "==4242==    by 0x1095A0: main (main.c:11)\n"
 "==4242==  Uninitialised value was created by a heap allocation\n"
 "==4242==    at 0x4848899: malloc (vg_replace_malloc.c:381)",
 "The buffer is filled before anything reads from it."},

{"printf_write_error", CAT_SYS, READ_TECHNICAL, CAT_SYS, true,
 "With stdout closed, write() fails and ft_printf still returns a count.",
 "close(1)                                = 0\n"
 "write(1, \"hello\\n\", 6)                  = -1 EBADF (Bad file descriptor)\n"
 "exit_group(6)                           = ?\n"
 "+++ exited with 6 +++",
 "A failed write makes ft_printf return -1, like the real one.", 0, 2},

{"printf_wrong_fd", CAT_SYS, READ_PLAIN, CAT_SYS, false,
 "The words leave through the machine's error channel, not its normal output.",
 "write(2, \"hello \", 6)                   = 6\n"
 "write(2, \"world\\n\", 6)                  = 6\n"
 "exit_group(0)                           = ?\n"
 "+++ exited with 0 +++",
 "Everything goes to descriptor 1, where printf puts it."},
};

static const int kBugTableSize = static_cast<int>(sizeof(kBugs) / sizeof(kBugs[0]));

const BugDefinition &bugDef(int index) { return kBugs[index]; }
int                  bugCount()        { return kBugTableSize; }

// ============================================================================
//  The projects.
// ============================================================================

static const int kLibftPool[]  = {0, 1, 2, 3, 4, 5, 21, 22, 23, 24, 25, 26};
static const int kGnlPool[]    = {6, 7, 8, 9, 10, 11, 27, 28, 29, 30, 31, 32};
static const int kPrintfPool[] = {12, 13, 14, 15, 16, 17, 33, 34, 35, 36, 37, 38};
static const int kB2brPool[]   = {18, 19, 20};

static const ProjectDefinition kProjects[] = {
{"libft", "Libft", "Your own standard library. Nothing else works until it does.",
 VOICE_LIBFT, kLibftPool, 12, {false, false, false},
 "Evaluator: %s's Libft holds up. Every function does what it says. 100/100.",
 "Evaluator: %s's Libft holds up, bonus included, and it does not leak a byte. "
 "125/125.",
 "Evaluator: I ran %s's Libft and it is still broken. Come back when it is not."},

{"get_next_line", "get_next_line", "One line at a time, from anywhere, forever.",
 VOICE_GNL, kGnlPool, 12, {false, false, false},
 "Evaluator: %s's get_next_line reads the file. All of it. 100/100.",
 "Evaluator: %s's get_next_line reads the file, and several files, and leaks "
 "nothing doing it. 125/125.",
 "Evaluator: %s's get_next_line still does not read the file properly. Fail."},

{"ft_printf", "ft_printf", "Reimplement printf. Variadic. No, you may not use printf.",
 VOICE_PRINTF, kPrintfPool, 12, {false, false, false},
 "Evaluator: %s's ft_printf matches the real one on every conversion. 100/100.",
 "Evaluator: %s's ft_printf matches the real one on every conversion and the "
 "bonus flags too. 125/125.",
 "Evaluator: %s's ft_printf disagrees with printf. printf wins. Fail."},

// Not in milestone 1.  It has no code, so two of the three tools are dead
// against it -- a real special rule rather than a reskin. (spec 6)
{"born2beroot", "Born2beroot", "No code. Just a machine, and your poor decisions.",
 VOICE_B2BR, kB2brPool, 3, {true, true, false},
 "Evaluator: %s's VM is configured, hardened and boring. 100/100.",
 "Evaluator: %s's VM is configured, hardened, boring, and the bonus partition "
 "layout is correct. 125/125.",
 "Evaluator: %s's VM does not survive a reboot. Fail."},
};

static const EquipmentDefinition kEquipment[EQ_COUNT] = {
{EQ_COFFEE, "DRINK", "Cluster Coffee Mug", "Coffee Mug", 30,
 "2 more days before the deadline.", "+2 days on the deadline",
 "Tastes like 3 AM in the cluster. Buys you time before the Black Hole."},
{EQ_DUCK, "DESK", "Rubber Duck", "Rubber Duck", 50,
 "Rules out one wrong type on bug 1 of every project.", "Rules out 1 type on bug 1",
 "Explain the symptom out loud. One suspect drops off the board."},
{EQ_HEADPHONES, "AUDIO", "Noise-Cancelling Headphones", "Headphones", 70,
 "A bug that spreads grows by 1 at most, not 2.", "Bugs spread by 1 at most",
 "Blocks out the cluster panic so ignored bugs cap out faster."},
{EQ_ZSHRC, "CONFIG", "Custom .zshrc Aliases", ".zshrc", 100,
 "Start every run with a second skill at Lv2.", "A second skill at Lv2",
 "Pre-baked flags for two tools. You walk into Milestone 1 dangerous."},
{EQ_MONITOR, "DISPLAY", "Second Monitor", "Second Monitor", 130,
 "The first wrong command in each project costs no day.", "First miss costs no day",
 "Docs on the left, terminal on the right. First dead end is free."},
{EQ_SANITIZER, "RIG", "Sanitizer Toolkit", "Sanitizer", 180,
 "Every command that hits does 1 more progress.", "Every hit does 1 more",
 "-fsanitize=address,undefined in your Makefile. Every hit cuts deeper."},
};

const EquipmentDefinition &equipmentDef(int index) { return kEquipment[index]; }

const ProjectDefinition &projectDef(int index) { return kProjects[index]; }
int                      projectCount()        { return 4; }
int                      milestone1ProjectCount() { return 3; }

} // namespace codam
