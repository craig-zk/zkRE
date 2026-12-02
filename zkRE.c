#if 0	// 1 to enable debug messages tracking DFA progress
   #define DFA_DEBUG	   1
   #define DEBUGCODE(code) code
#else
   #define DEBUGCODE(code)
#endif

#if 0		// print various stats
   #define DFA_STATS	   1
   #define STATSCODE(code) code
#else
   #define STATSCODE(code)
#endif

// Formated for mono spaced font and [hard] tabs (==8)

/* Date stamp: 2026-12-01
*****************************************
Synopsis: Regular expression engine with ERE syntax for ASCII text.

Syntax: {}[]()^$.|*+?\  \d\D  \s\S  \w\W \<\>  \0 .. \9  (?:) (?:i) (?:-i)
    d (digit), s (space), w (word), <> (begin/end word), 
    (?:) non-capturing, (?:i) case insensitive, (?:-i) case sensitive (default)
See below for details.

A non-recursive back tracking regular expression engine.

Two C files: zkRE.[ch], no memory allocation, thread safe, public domain

Limitations:
 - NO support for non-ASCII (8 bit) text
 - Some group closures not supported, eg (a+)+a, (.+a)+b, (a+|(b|c))+
   To close a group, the group must have an "unambiguous" stopping point and
   no nested alternations.
 - Group values can differ from recursive engines (eg PCRE) or POSIX RE
    * Count and index can differ
      eg "a(b)|c(d)|a(e)f" match"aef" --> \1=="e", not \1==\2=="", \3=="e"
 - Alternation is longest match wins:
    (ab|abc) and (ab|abc)+ match "abc" --> "abc" vs "ab" PCRE
 - Search returns one of two results: found, not found (which includes
   failure due to insufficient resources, info can be requested).
 - The width of the match tree is limited: viewing a match as a breadth
   first search, the number of nodes/level is limited: ".*a" match
   "1234a67890" is width 11, ".*(a|b)" doubles the width. The compiler
   tweaks and the VM prunes to control growth, not always successfully.
 - Degenerate explosive growth doesn't happen with single character and fixed 
   width closures (eg ".*a.*b.*c.*d", "a*a*ab", "(abc)*", "(....)*"). 
   More work is being done.
 - The better engines are guarantee (O(m*n) m==[dn]fa.len, n==search text len).
   Not me, sometimes I can do better (when finding a match), other 
   times *much* worse (see "speed table" for examples).

Tests: 1,200+ hand written tests, 221 are Henry Spencer's regular
expression tests (10 of which were modified).

Examples:
// clang egRE.c zkRE.c
// clang will compile tail call VM, gcc & MSVC won't so they get a big switch
// No speed difference

#include <stdio.h>
#include <string.h>
#include "zkRE.h"

static void doRE(char *re, char *text, int flags){
   char *tags[2 * RE_MAX_TAG], *ptr;   // tags is optional
   Byte  dfa[2000];
   int   n,s;

   n = sizeof(dfa);
   if( (ptr = regExpCompile(re,0x00,dfa,&n,0)) ){ printf("%s\n",ptr); return; }
   printf("%s --> %d byte DFA\n",re,n);
   if(regExpMatch(dfa,text,tags,flags,0)){
      printf("Match: %s  %s",re,text);
      if(tags[1]){
         n = tags[RE_MAX_TAG + 1] - tags[1];
         strncpy((char *)dfa,tags[1],n);
         dfa[n] = '\0';
         printf("\t\\1 == %s",dfa);
      }
      printf("\n");
   }
}
int main(int argc, char* argv[]){
   doRE("(ab|a)bc","abc",0x0);          // match \1 == "a"   (25 byte DFA)
   doRE("(dog|cat)\\1","catcat",0x0);   // match             (30 byte DFA)
   doRE("(a.c){1,2}","abcadcaec",0x0);  // match \1 == "adc" (22 byte DFA)
   doRE("(ab*c)+","abbbcacab",0x0);     // match \1 == "ac"  (24 byte DFA)
   doRE("a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?aaaaaaaaaaaaaaa",
        "aaaaaaaaaaaaaaa",0x0);         // match             (86 byte DFA)
   doRE("(\\d+)\xC2\xB0",         // UTF-8 °, note count: -->((37,4),"75")
         "At the tone, the temperature will be 75\xC2\xB0""F",RE_SEARCH);
   doRE("(test\\w*)","it was a testing time",RE_SEARCH);  // \1 == "testing"
   return 0;
}
---------------------------------------
// More examples:

zkl: var r=RegExp(0''^(aa|a)+')		# 23 byte DFA
zkl: t:=Time.Clock.runTime; r.search("a"*100_000); Time.Clock.runTime-t
0.01142
zkl: r.matched
L(L(0,100000),"aa")

zkl: var r=RegExp(0''^(?:a+)+b')	// (?:a+)+a won't compile, ambiguous
zkl: t:=Time.Clock.runTime; r.search("a"*100_000 + "b"); Time.Clock.runTime-t
0.000759
zkl: r.matched
L(L(0,100001))

zkl: var r=RegExp(0''(.*) (.*) (.*) (.*) (.*)')		# 42 byte DFA
zkl: var txt = ["a".."e"].apply('*(10_000)).concat(" ")  # "aaa bbb ccc ddd eee"
zkl: t:=Time.Clock.runTime; r.search(txt); Time.Clock.runTime-t
4e-05
zkl: r.matchedNs
L(L(0,50004),L(0,10000),L(10001,10000),L(20002,10000),L(30003,10000),L(40004,10000))

//////////

zkl: var d=File("VM/zkRE.c").read()   // has (65O) 253-0001. in last line
Data(183,177)

zkl: var r=RegExp(0''(\d{3}-|\(\d{3}\)\s+)(\d{3}-\d{4})')	# 61 bytes
zkl: t:=Time.Clock.runTime; r.search(d,True); Time.Clock.runTime-t
0.001379
zkl: r.matched
L(L(182995,14),"(65O) ","253-OOO1")    // 65"O" is zero, don't match here
#GNU grep -P  --> 0.006s

zkl: var r=RegExp(0''.*(\d{3}-|\(\d{3}\)\s+)(\d{3}-\d{4})')	# 48 bytes
zkl: t:=Time.Clock.runTime; r.search(d); Time.Clock.runTime-t
1.9e-05
zkl: r.matched
L(L(0,183009),"(65O) ","253-OOO1")
#GNU grep -P  --> 0.007s

zkl: r=RegExp(0''[ -~]*ABCDEFGHIJKLMNOPQRSTUVWXYZ$')	# 69 bytes
zkl: t:=Time.Clock.runTime; r.search(d,True); Time.Clock.runTime-t
0.00128 // short circuits by noting that ABC...XYZ is not contained in text
      // ie strstr() and fail 2,786 times, up to this comment @ character 2,786
#GNU grep --> 0.005s
*************************************
*/


/* zkRE.c - Regular expression pattern matching and searching
 *
 * UTF-8: No. Eight bit safe but multibyte characters in the DFA are going
 * to cause problems, as in works but wrong results, such as in sets, single
 * character closures. Searching UTF-8 should see no issues.
 * 
 * By:  Ozan S. Yigit (oz), Dept. of Computer Science, York University
 * Mods, oh so many mods (such as "|", CLOP, STR and HOLDS, tail call engine,
 *   {}, "back tracking" for "|?*+{}", fibers).
 * C Durland craigd@zenkinetic.com
 *
 * These routines are the PUBLIC DOMAIN equivalents of regex routines as
 * found in 4.nBSD UN*X, with minor extensions.
 * Since moved towards Extended Regular Syntax (ERE) and PCRE behavior, with
 * *no* plans for complete compatibility.
 * 
 * These routines are derived from various implementations found in software
 * tools books, and Conroy's grep.  They are NOT derived from
 * licensed/restricted software.  For more interesting/academic/complicated
 * implementations, see Henry Spencer's regexp routines, or GNU Emacs
 * pattern matching module.
 * Note: I think I'm gettting closer to parity with ERE engines (CD).
 *
 * DFA = Deterministic Finite Automata. Read as NFA (Non-Deterministic)
 * Routines (also in zkRE.h) See also regcomp(3), regexec(3):
 *   -regExpCompile: Compile a regular expression into a DFA.
 *	Returns: NULL if OK, else error string
 *	1000 is a decent DFA size for run of the mill expressions,
 *	3000 will handle some pretty nasty machine generated ones.
 *	I like to use a big buffer and post allocate.
 *   -regExpMatch: Run the DFA to match a pattern.
 *   -dfaDump: Print the DFA.
 *   -dfaSz: Return the size, in bytes, of a DFA. Zero, or seg fault, if
 *      garbage.
 * See the actual routines, or zkRE.h, for signatures what the paramaters are
 *    and flags are.

 * Regular Expressions:
 *   Definition: Longest: Farthest, right most, end point. It is *not* "the
 *		 	most characters".
 *   [1]  char		Matches itself, unless it is a special
 *                      character (metachar): . \ [ ( | * + ? ^ $ sometimes {
 *
 *   [2]  .		Matches any character.
 *
 *   [3]  \		Matches the character following it, except
 *			when followed by one of: 123456789<>dDsSwW
 *			See [9 - 13]
 *			It is used as an escape character for all other
 *			meta-characters, and itself.  When used in a set
 *			([4]), it is treated as an ordinary character.
 *
 *   [4]  [set]		Matches one of the characters in the set.
 *                      If the first character in the set is "^",
 *                      it matches a character NOT in the set. A
 *                      shorthand S-E is used to specify a set of
 *                      characters S upto E, inclusive. The special
 *                      characters "]" and "-" have no special
 *                      meaning if they appear as the first chars
 *                      in the set. Does not case fold.
 *                      Example:   Matches:
 *			--------   -------
 *			[a-z]	   Any lowercase alpha.
 *
 *			[^]-]      Any char except ] and -.
 *
 *			[^A-Z]     Any char except uppercase alpha.
 *
 *			[a-zA-Z]   Any alpha.
 *
 *                      [a-b-c] == [a-bb-c] == [a-c]
 *                      [a-a] == [a]
 *			[-abc] == [abc-]  Match -, a, b, c.
 *
 *			[]] == ]   Match "]"
 *			[]-]	   Match only "-]".  This is a set ([-])
 *				   and a character (]).
 *			[z-a]      Nothing and is an error.
 *
 *   [5]  *		Any regular expression form [1 - 4, 10 - 12, 14], 
 *			followed by closure char (*) matches zero or more
 *			matches of that form. Not [9] because I'm lazy..
 *		        Greedy (right most priorty), the longest match is
 *		        given preference.
 *	 (a.b)*		Note for [14]: Only if [14] does not fork, so no
 *	 		  (.*a)+b. Does work:  (a.b)*  (a*b)*  (a|b)*
 *			The compiler & VM make efforts to reduce forking
 *			  but more work could to be done.
 *                      Back tracks. See [18].
 *
 *   [6]  +		One or more, otherwise same as [5]
 *                      Greedy: the longest match is given preference.
 *                      Back tracks. See [18].
 *
 *   [7]  ?		None or one, otherwise same as [5]
 *                      Greedy: the longest match is given preference.
 *                      Back tracks. See [18].
 *
 *   [8]  {n}		Match exactly n times == {n,n}
 *	  {min,}	Match min or more times. {min,0} == error
 *	  {,max}	Match up to max times == {0,max}
 *	  {0,max}	Match "at most" max times. {0,0} == error
 *	  {m,n}		Match at least min times, but not more than max times.
 *	  {0} {,0} {0,0} Invalid. Because I say so.
 *			If not one of these forms, match the characters.
 *			   eg {,} --> \{,\}, "{m,n}" --> \{m,n\}
 *			m>n==error, m or n > 255 == error
 *			x* y+ z? is equivalent to x{0,} y{1,} z{0,1}
 *			A variant of [5], back tracks. See [18].
 *              
 *   [9]  \1 \2\ \3	A \ followed by a digit 1 to 9 matches [verbatum] 
 *			whatever a previously tagged regular expression ([14]) 
 *			matched.
 *			WARNING! Back references can cause *EXTREME* speed
 *			issues as they turn off some important closure
 *			optimizations. Usually not a problem but when it
 *			is, it is really painful (as in hours). Not
 *			something I can predict at compile time.
 *			Turn off with the RE_NO_REFS compiler flag.
 *
 *  [10]  \d \D		Match (or not) digit: [0-9], [^0-9]
 *
 *  [11]  \s \S		Match (or not) whitespace: Typically "\t\n\r\f\x0b"
 *  
 *  [12]  \w \W		Match (or not) alphanumeric (word): 
 *			Typically "[A-Za-z0-9_]". Varies as app can change
 *			the definition.
 *			
 *  [13]  \<		A regular expression starting with a \< construct
 *	  \>		and ending with a \> construct, restricts the
 *			pattern matching to the beginning of a word,
 *			or the end of a word.  A word is defined to be
 *			a character string beginning and/or ending with
 *			[12].  It must also be preceded and/or followed by
 *			any character outside those mentioned.
 *
 *  [14]  (		A regular expression in the form [1] to [13], enclosed
 *			  as (form) matches what form matches. The
 *			  enclosure creates a set of tags, used for [9]
 *			  and for pattern substution. The tagged forms are
 *			  numbered starting from 1.
 *			They also group "|"s [15], ie () has higher
 *			  precedence than |
 *	  (?<option>	Set an option. Error if invalid. Use (\? to bypass.
 *	  (?:		Tagless (non-capturing) group: match not saved.
 *			The compile and run time flag RE_ALL_TAGS_COSMETIC
 *			turn all tags into cosmetic tags.
 *	  (?i) (?-i)	Toggle case >i<nsensitive character matching. Global.
 *			The RE_CASEi [compile] flag is the same as
 *			prepending "(?i)" to a pattern. There is no run
 *			time option.
 *
 *  [15]  A|B     	Matches subexpression A, or failing that, matches B.
 *                      Longest match wins as does first to match all text.
 *                      (|) == noop/success
 *			Preference is left to right (eager/left most
 *			  priorty) but not guaranteed, there are cases
 *			  where a "right" path can match all text before a
 *			  "left" path.
 *      		() has precedence. 
 *      		Back tracks. See [18].
 *
 *  [16]		A composite regular expression xy where x and y
 *                      are in the form [1] to [14] matches the longest
 *                      match of x followed by a match for y.
 *
 *  [17]  ^		A regular expression starting with a ^ character
 *	  $		and/or ending with a $ character, restricts the
 *                      pattern matching to the beginning of the text,
 *                      or the end of text. [anchors]
 *                      ^(abc$|^cde)$
 *			Does not know about '\n'.
 *
 *  [18]  "Back tracking". The RE is traversed and the path with the
 *	  longest total match (the path that consumes the greatest amount
 *	  of text) wins. Precedence is given to greedy behavior ([5-8] and
 *	  left to right in OR clauses ([15], eager). If multiple paths
 *	  have the same "winning" length, the first to get there wins. The
 *	  first to match the entire text wins (the longest possible). A
 *	  dynamic tree is built during match with [5-8 & 14] as branches.
 *	  This behavior is designed to mimic "traditional" RE behavior
 *	  (recursive decent engines) with the least amount of
 *	  effort/recursion.
 *	  It is NOT Posix behavior and can conflict with PCRE.
 *  [19] If you need speed, set RE_NO_REFS! Back references [9] can be death
 *       for closures that cover a lot of text.
 *       Then try RE_1ST_MATCH, RE_ALL_TAGS_COSMETIC or pass 0 for tags.
 *	 They can be faster (for REs with lots of choice). They will
 *	 return the same yes/no but tags and length of match will differ
 *	 from a "full" match. If there is no match, 1st match won't help.
 *
 * Acknowledgements:
 *   HCR's Hugh Redelmeier has been most helpful in various stages of
 *   development.  He convinced me to include BOW and EOW constructs,
 *   originally invented by Rob Pike at the University of Toronto.
 * References:
 *   Software Tools		Kernighan & Plauger
 *   Software Tools in Pascal	Kernighan & Plauger
 *   Grep [rsx-11 C dist]	David Conroy
 *   ed - text editor		Un*x Programmer's Manual
 *   Advanced editing on Un*x	B. W. Kernighan
 *   RegExp routines		Henry Spencer
 *   Russ Cox:
 *     Implementing Regular Expressions : https://swtch.com/~rsc/regexp/
 *     "Regular Expression Matching Can Be Simple And Fast"
 *        https://swtch.com/~rsc/regexp/regexp1.html 
 *     "Regular Expression Matching: the Virtual Machine Approach"
 *        https://swtch.com/~rsc/regexp/regexp2.html
 *   Andrew Gallant's Blog : "Regex engine internals as a library"
 *      https://burntsushi.net/regex-internals/
 *   https://en.wikipedia.org/wiki/Regular_expression
 *   https://en.wikipedia.org/wiki/ReDoS : RE denial of service (ReDoS)
 *   The Stack Overflow Regular Expressions FAQ:
 *      https://stackoverflow.com/questions/22937618/reference-what-does-this-regex-mean/22944075#22944075
 *   https://wiki.haskell.org/Regular_expressions#.28apple.7Corange.29
 *   https://wiki.haskell.org/Regex_Posix : Posix compliant Regex bugs
 *   https://regexr.com/
 *   https://regex101.com/
 *   https://www.debuggex.com/	<---- really nice visuals
 *
 * Notes:
 *  This implementation uses a bit-set representation for character sets for
 *    speed and compactness.  Each character is represented by one bit in a
 *    N-bit block.  Thus, SET or NSET always takes a constant M bytes in the
 *    internal dfa, and SET/NSET does a single bit comparison to locate the
 *    character in the set. N is 128 for 7 bits ASCII and 256 for 8 bit
 *    data. Thus M is 16 or 32 bytes.
 *  Put CLO in front of what gets closed for ease of interpreting.
 *  Put END at end of what gets closed to limit recursion.
 *  As I was adding back tracking, I read Russ Cox's papers on regular
 *    expressions & Thompson NFAs and changed my approach (ie said "ohh, I
 *    like that!) and multi-threaded the engine (see references). But did
 *    not use the Thompson construction, woe is me. A great many brain cells
 *    where harmed in attempts to achive [somewhat] compariable performance.
 *    Minimal recursion.
 * Examples:
 *	pattern:	foo*.*
 *	compile:	CHR f CHR o CLO CHR o END PACMAN CLO ANY END END
 *	matches:	fo foo fooo foobar fobar foxx ...
 *			PACMAN (optional) indicates back tracking not needed
 *			for .* (ie rest of text is matched)
 *
 *	pattern:	fo[ob]a[rz]	
 *	compile:	CHR f CHR o SET bitset CHR a SET bitset END
 *	matches:	fobar fooar fobaz fooaz
 *
 *	pattern:	foo\\+
 *	compile:	CHR f CHR o CHR o PACMAN CLOP CHR \ END END
 *	matches:	foo\ foo\\ foo\\\  ...
 *
 *	pattern:	(foo)[1-3]\1	(same as foo[1-3]foo)
 *	compile:	BOT 1 CHR f CHR o CHR o EOT 1 SET bitset REF 1 END
 *	matches:	foo1foo foo2foo foo3foo
 *
 *	pattern:	(fo.*)-\1
 *	compile:	BOT 1 CHR f CHR o CLO ANY END EOT 1 CHR - REF 1 END
 *	matches:	foo-foo fo-fo fob-fob foobar-foobar ...
 *
 *	pattern:	(?:ab|a)bc
 *	compile:	NODE CHR a CHR b AORB 0 0 CHR a EDON CHR b CHR c END
 *	matches:	abc abbc
 *
 *	pattern:	a?a?a?a?a?a?a?a?a?a?aaaaaaaaaa    "a?"*n + "a"*n, n=10
 *	compile:	ONE CHR a END <repeat> STR 11 aaaaaaaaaa\0 END
 *	matches:	aaaaaaaaaa  "a"*(x >= n)
 *	This is Russ Cox's nasty case that causes great discomfort for
 *	recursive engines. Not an issue for me although I can dead lock
 *	(:-). 20 fibers can handle n==19, 30 Fibers can handle n==29
 *	quickly.
 *	
 *	See mndfa (search below) for an example of encoding a DFA into an
 *	array and running it. Don't do that because I *will* change the op
 *	codes, use regExpCompile() at runtime.
 */

//#define EXTEND	// \bnfrt: "\n" --> newline, "\t" --> tab, etc

#define _GNU_SOURCE	// memrchr (not on Windows)
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>	// offsetof
#include <string.h>
#if HOME_BREW_CTYPE_H	// your versions of isalnum, isdigit, isspace, isword
   #include "char.h"	// kinda silly to hardwire the name
#else
   #include <ctype.h>	// most of us
#endif

#include "zkRE.h"	// constants, types and prototypes for this code

#define END	  0
#define CHR	  1	// character		:: CHR  <character>
#define CHRi	  2	// case insensitive CHR :: CHRi <lowercase character>
#define ANY	  3	// .			:: ANY
#define SET	  4	// set: [...]		:: SET bitset
#define NSET	  5	// not set: [^...]	:: SET bitset
#define BOL	  6	// beginning of text: ^ :: BOL
#define EOL	  7	// $: end of text	:: EOL
#define BOT	  8	// (: beginning of tag	:: BOT <n>  Open Tag
#define EOT	  9	// ): end of tag	:: EOT <n>  Close/set tag
#define BOW	 10	// \<: beginning of word
#define EOW	 11	// \>: end of word	:: EOW
#define REF	 12	// \1 .. \9: tag reference :: REF <1-9>
#define DIGIT	 13	// \d: match isdigit()	:: DIGIT
#define N_DIGIT	 14	// \D: match !isdigit()
#define SPACE	 15	// \s: match isspace()
#define N_SPACE	 16	// \S: match !isspace()
#define ALPHA	 17	// \w: match isalnum() + "_" (Alphanumeric+)
#define N_ALPHA	 18	// \W: match !\w
#define CLO	 19	// *: closure: none or more :: CLO  dfa END
#define CLOP	 20	// +: one or more	    :: CLOP dfa END
#define ONE	 21	// ?: none or one	    :: ONE  dfa END
#define CLOMN	 22	// a{m,n}		    :: CLOMN M N dfa END
#define AORB	 23	// A|B, (A|B) :: AORB <open tags> <hops to sibling OR>
#define NODE	 24	// Begin node: a node is a group with OR, tree vertex
#define EDON	 25	// End node
#define STR	 26	// Match string :: STR <byte len><string>
#define HOLDS	 27 // OPTIONAL. text must hold STR :: HOLDS <top hops to STR>
#define PACMAN	 28	// Next closure op doesn't fork :: PACMAN CLO | CLOMN
#define DOTSTAR	 29	// .* <unknown> :: .*[ab], .*.
#define DOTSTARb 30	// .*(b) :: DOTSTARb b
		 // .* CHR | STR :: DOTSTARb 0 CHR a | DOTSTARb 0 STR n text
#define DOTSTARz 31	// .*\d :: DOTSTARz 10 0123456789'\0'
#define OIE	 32	// if seen, one pass only


#define LAST_OP  32	// so I can do sanity checks

// PACMAN is a possessive quantifier: a*b == a*+b == PACMAN a* b

#define PREFIX	0xf0	// Fake op: Eagar .*: PREFIX 3 abc\0 or PREFIX 1 '\0\0'
#define STAKE	0xf1	// Fake op used during compile

#define PFXHEADERSZ	 3 	// PREFIX n ... \0

    // CLO flags for (a)*
#define CLO_PACMAN	0x01	// unambiguous stopping point: a*b (vs a*a)
#define CLO_VWIDTH	0x02	// variable width: (a*b)* or NODE forks
#define CLO_TAGS	0x04	// sets noncosmetic tags: (a)* vs (?:a)*
#define CLO_LONG	0x08	// size is two bytes
#define CLO_ONE		0x10	// 

   // constants for op sizes
#define ORSZ		3 	// AORB tags moreor
#define BOTSZ		2 	// BOT/EOT n
#define CLOHEADERSZ	4 	// CLO/CLOP BOT sz flags
#define CLOMNHEADERSZ	6 	// CLOMN M N BOT sz flags

    // Skip values for CLO XXX to skip past the closure
#define ANYSKIP		2 		// CLO ANY|DIGIT|..    END
#define CHRSKIP		3		// CLO CHR chr	       END
#define SETSKIP		(2 + BITBLK)	// CLO SET 16/32bytes  END


   /* Notes on HOLDS: An attempt to fail fast if text doesn't hold a string.
    * This assumes memmem/strstr is "reasonably" quick and the DFA would not
    * be, eg, matching a big text with ".*expression". Or actually
    * searching: move==1.
    */
#define DO_HOLDS   1
#define ANDTHENULL 1 // 0|1: gotta be 1 for Windows as they don't have memmem(3)

#if __clang__ || __GNUC__	// _GNU_SOURCE !!!??? how to detect memrchr?
  #define HAVE_MEMRCHR	1	// This can be huge for .*, as in 2.5X - 400X
#else
  #define HAVE_MEMRCHR	0	// Windows does not have memrchr(3)
#endif

#define IS_ALPHA(c)	(isalnum(c) || c == '_')     // upper/lower + digits

#define PAYLOAD		0	// experimental, don't use

/* ******************************************************************** */
/* **************************** Bit Tables **************************** */
/* ******************************************************************** */

/* Bit table:  a string of bits stored in an array of char
 *     .-----------------------------------.
 *     |01234567|89012345|67890123|45678901|
 *     `-----------------------------------'
 *   bits: [0]      [1]      [2]      [3]
 * To find what bucket the nth bit is in (8 bits per bucket):
 *       bit_bucket(n) = bits[n/8]
 *   It might be a good idea to restrict n so it doesn't index outside its
 *     range (only works if number of bits is a power of 2):
 *       n = n & ((max_n - 1) & ~7)  where max_n is a power of 2
 *     The ~7 is just to get rid of the lower bits that won't do anything
 *	 anyway.
 * The nth bit in the bucket is n mod 8 (ie the lower 3 bits of n (0-7) are
 *   the bit position):
 *       bit_flag(n) = 1 << (n & 7)
 * To find the state of the nth bit (0 == off and !0 == on):
 *       bit_bucket(n) & bit_flag(n)
 * To set the nth bit:
 *       bits[bit_bucket(n)] |= bit_flag(n)
 * Notes:
 *   The bits are stored in a character array so that the array can be
 *     easily copied without worrying about alignment (ie can use a loop as
 *     well as memcpy()).
 *   This is based on two's complement math.
 */

    /* The following defines are for character set size. 128 for straight
     * ASCII, 256 for Euro ASCII (ISO/IEC 8859-1/Latin-1 8 bit characters).
     */
#define MAXCHR	 256		//  128 or  256
#define BLKIND	0xf8		// 0x78 or 0xf8

    // The following defines are not meant to be changeable.
    // They are for readability only.
#define CHRBIT	8
#define BITBLK	MAXCHR/CHRBIT		// 16 or 32 bytes
#define BITIND	0x7

    /* Add or check to see if character is in bit table (character set).
     * Note:
     *   When calling these routines, make sure c is an unsigned char (or
     *     int) so if it has the high bit set, casting it to an int won't
     *     make it a large negative number.
     *   If c >= MAXCHR, bad things probably happen. And nobody checks.
     * It would be nice to add a guard for the 7 bit case: ((c)&0x80==0) && ...
     *    Then I could use it in for 8 bits. If space was an issue
     */
#define ISINSET(bittab,c) ((bittab)[((c) & BLKIND)>>3] & (1<<((c) & BITIND)))
#define CHSET(  bittab,c)  (bittab)[((c) & BLKIND)>>3] |= 1<<((c) & BITIND)

static void chset(Byte bitTable[BITBLK], Byte c){ CHSET(bitTable,c); }

static Byte *dfaScanForward(Byte *dfa, int stopAt, int inThisNode, Byte **);

#if HOME_BREW_CTYPE_H	// isalnum, isdigit, isspace, isword
   #define IS_WORD(c)	isword(c)	// not in <ctype.h>
#else
   static Byte wordTable[BITBLK]; 	// bit table for word definition
   static int  wordTableDefined = 0;

   #define IS_WORD(c)	ISINSET(wordTable,c)
   //static int isword(int c){ return IS_WORD(c); }	// for debugging
#endif

    // This code has optimizations that assume match is case sensitive
#define CEQ(a,b) 	((a) == (b))		// character ==
    // a is lowercase letter, B is character of unknown case
    // (B | 0x20) maps [a-zA-Z] to [a-z], other chars map elsewhere
    // Haven't thought about UTF-8
#define CEQi(a,B) 	((a) == ((B) | 0x20) )


  /////////////////////////////////////////////////////////////////////////
 ////////////////// Compile Expression to DFA/NFA ////////////////////////
/////////////////////////////////////////////////////////////////////////

#define RE_SLOP	50	// dfa compilation overflow protection

#define STORE(x)	(*mp++ = x)  // RE_SLOP guards against overflow
 
      // info for and about (), |
typedef struct{ int sz, maxSz; Byte *mp; char string[270]; } Str;
typedef struct{ 
   int   tagc,    nodeId, orCnt, hasOR, cosmetic, hast, forks, vwidth;
   Byte *orAddr, *botAddr;
}Tag;

typedef struct{
   UChar *p0;
   Byte  *dfa, *endDFA, *mp, *digitSet, *tagLog, *stake, *sp;
   int    tagi, tagc, ortagc, nakedOR, casei, oie;
   Str   *str;
   Tag   *tagstk;
   unsigned nodeId, orCnt, flags;
   ReErrorInfo *epac;
}CompileState;		// since I'm not "properly" recursive

#define _BADPAT(dfa,msg)	return (dfa[1] = END, msg)
#define  BADPAT(dfa,msg)	return badpat(msg,p,cscape)
static char *badpat(char *msg, UChar *p, CompileState *cs){
   if(cs->epac){ // if I have a buffer, return the offset of the error
      ReErrorInfo *ep = cs->epac;
      int	   n, i;
      char	  *txt = ep->txt;

      n = cs->epac->n = p - cs->p0; 
      if(!n) *txt = '0';	// txt was zero'd
      // very low budget itoa, sprintf: "%d : %s".fmt(n,msg)
      for(i = 0; n; n /= 10, i++) txt[i] = (n % 10) + '0';	// n==0 -->""
      for(n = 0, i--; n < i; n++, i--)	// reverse digits
         { char d = txt[i]; txt[i] = txt[n]; txt[n] = d; }
      strcat(strcat(txt," : "),msg);
      cs->epac->errorMsg = txt;
      _BADPAT(cs->dfa,ep->txt);
   }
   _BADPAT(cs->dfa,msg);
}

static UChar *storeCHR(char, Byte *mp, Str *, int casei);
static char  *compile(UChar *p, CompileState *, int justLooking);
static int    packRat(UChar *p, Byte *, Tag *tp, Byte *b, CompileState *, char **error);
static Byte  *hooverPrefix(Byte *dfa, Byte *mp);
static Byte  *chr2str(
	   UChar *lp, Byte *mp, Str *, int movePrev, int tagi, Tag *tagstk);

#define COSMO_TAGS	(RE_MAX_TAG*5)	// (?:a): not a run time resource
#define MAX_PREFIXES	15		// want (\d+|\(\d)+ == [(0-9]

   // DFA flags: byte zero of DFA
#define DFAF_HAS_REFS	2	// (abc)\1
#define DFAF_PINNED	4	// ^abc or .*abc

#define EOPAT(bopat) (&(bopat)[RE_MAX_TAG])  // bopat/eopat are one vector

    /* Compile RE to internal format & store in dfa[]
     * Input:
     *   pat:   Pointer to regular expression string to compile.
     *   flags: Bits
     *       RE_NO_REFS: Disable back references: \1
     *       RE_CASEi: Turn on case insensitive matching. Same as (:i)
     *       RE_ALL_TAGS_COSMETIC: Turn () into (?:)
     *   dfa:   Pointer to dfa[*dfaSz] where DFA will be stored
     *   dfaSz: Pointer to size of buffer allocated for DFA.
     *          Returns size actually used. You can allocate & copy dfa.
     *   ReErrorInfo: Filled in if match failed badly. Can == 0.
     *          Cleared in any event.
     * Returns:
     *   NULL:  RE compiled OK.
     *   	Pointer to error message. *DON'T* use the resulting DFA!
     *   	  Well, you can, I check..
     *   	If ReErrorInfo, the error message has the column of the
     *   	  offending character prepended, which is also in ->n.
     *   dfaSz: Modified to size of actual DFA
     */
char *regExpCompile(char *pattern, int flags, 
		    Byte dfa[], int *dfaSz, ReErrorInfo *epac)
{
      // tagstk holds which tag is open (see tagLog) & 
      // the previous & current siblings of the OR tree
   Tag   tagstk[COSMO_TAGS] = { 0 }; // subpat tag & OR tree stack
   char *s;	// error msg
   Byte
        *mp = dfa,		// dfa pointer for STORE
         digits[BITBLK]     = { 0 }, // [0-9] so can [0-9] --> DIGIT
         tagLog[RE_MAX_TAG] = { 0 }; // log of which tags hold data, are open
   int	 n, nakedOR;		// top level OR, ie outside of any group
   Str   str;			// buffer for chr to string compression
   CompileState cscape = { 0 };

   cscape.flags = flags;
   cscape.casei = (flags & RE_CASEi);
   cscape.epac  = epac;
   if(epac) memset(epac,0,sizeof(ReErrorInfo));

   if(*dfaSz < (20 + RE_SLOP))
      _BADPAT(dfa,"regExpCompile: dfa array too small to hold anything meaningful");
   DEBUGCODE( memset(dfa,0,*dfaSz); )	// makes my life easier

   STORE(0);			// DFA flags
   *mp = END;			// "initialize"
   str.sz = str.maxSz = 0;

   for(n = '0'; n <= '9'; n++) CHSET(digits,n);	// [0-9] --> DIGIT

   #if !HOME_BREW_CTYPE_H
	// Build a bit table definition of a word. Done once.
        // Not thread safe: if matters, call regExpCompile(".") very early
	// !!! just make this local and build every time like digits
   if(!wordTableDefined){
      wordTableDefined = 1;
      for(n = 0; n <= MAXCHR; n++) if(IS_ALPHA(n)) CHSET(wordTable,n);
   }
   #endif //HOME_BREW_CTYPE_H

   cscape.p0	   = (UChar *)pattern;
   cscape.dfa	   = dfa;
   cscape.mp	   = cscape.sp = mp;
   cscape.endDFA   = dfa + *dfaSz - RE_SLOP;  // space available w/overflow checking
   cscape.str	   = &str;
   cscape.tagstk   = tagstk; cscape.tagLog = tagLog; cscape.tagc = 1;
   cscape.digitSet = digits;
   // other fields have been initialized to zero
   
   if(pattern == 0 || *pattern == '\0')
      _BADPAT(dfa,"regExpCompile: \"\" is a bad regular expression");

   if( (s = compile((UChar *)pattern,&cscape,0)) ) return s;

   if(cscape.tagi > 0) _BADPAT(dfa,"regExpCompile: Unmatched (");

   nakedOR = cscape.nakedOR;	// will be used in post
   mp	   = cscape.mp;		// ""

   /*  a|b|c  --> (?:a|b|c)
    * ^a|b|c  --> (?:^a|b|c), ^ is not global
    *  a|b|c$ --> (?:a|b|c$), $ ""
    */
   if(nakedOR){	// top level OR, wrap DFA in Node
      memmove(dfa + 1, dfa, (mp - dfa));	// move an extra byte, RE_SLOP
      *(dfa + 1) = NODE;
      mp++;
      STORE(EDON);
   }

   STORE(END);

   /////////////////////////////// post process DFA

   /* Ponder:
    * -Reverse anchored: If pattern ends with $ & HAVE_MEMRCHR: PREFIX -->
    *    eagar DOTSTARz (almost: no longest). Or if have reverse DFA, start
    *    at end
    * -Expand PREFIX: (abc|def) --> FAX 2 ABC\0DEF\0
    *    (a|b)a --> aa  actually, generalize that, ie reduce to aa
    * -Convert a*abc to a*bc, PACMAN applies
    *    (a|b) --> ([ab])
    * -Common prefix: (dog|dogs) --> dogs?, a(bc\d) --> abc
    * -Group holds: (cat|dog) --> HOLDS1OF(cat,dog)
    *   ??Search for any of: find any of ("cat","dog")
    *   ?Only not common combos ie don't sit in memchr/fork loop with lots
    *     of noops
    *   There are algorithms for multi string search such as "teddy",
    *     Aho-Corasick, Commentz-Walter
    *   Rust RE, ripgrep have good write ups.
    * -Common suffix???: (a|ba|cba) --> (|b|cb)a   and do what? holds?
    * -Disjoint sets: (abc|xyz) --> jmpTable(a:A, x:X) (A:bc|X:yz)
    *   Good for: don't need to fork
    *   Or compiler tells OR one op can decide which branch to continue
    *   Differerent from PACMAN, PACMAN can have multiple wins
    * -If RE ends with $, consider starting at end and repeat: back up, match
    * -If reverse(dfa) exists:
    *   -If RE has STR in middle and RE_SEARCH, strstr to that and match
    *   left and right. This can be dicy.
    *   Or if line oriented, back to start of line
    * - Line oriented RE_SEARCH: use STR to find a line, back up to start of
    *    line, match. No match --> repeat
    *//////////////////////////////////////////////////////


   {	// "(aaa)*", at start, is special (see gliderGun)
      Byte *dfa1 = dfa + 1;
      while(*dfa1==BOT) dfa1 += 2;	// (((aaa)*))
      if((*dfa1==CLO || *dfa1==CLOP) && dfa1[1]==BOT)
	 dfa1[2] |= CLO_ONE;
   }

   mp = hooverPrefix(dfa,mp);	// for RE_SEARCH at runtime

   /* If there is a DOTSTAR in the "main" line (ie *all* paths must contain
    *   that DOTSTAR, a choke point), once that DOTSTAR has run, we know if
    *   there is a winner or not. A less restrictive DFAF_PINNED.
    * Node before DOTSTAR (eg "(a|b).*c") means there are disparate paths to
    *   DOTSTAR which means a longer path can preempt the shorter one.
    * Back references nuke OIE  !!! not always, should figure this out
    * hooverPrefix sets dfaFlags
    */
   if(cscape.oie && !(*dfa & (DFAF_HAS_REFS | DFAF_PINNED))){
      Byte *dfa1 = dfa + 1, *ds, *dsb, *node;

      if(*dfa1 == PREFIX) dfa1 += PFXHEADERSZ + dfa1[1];

      node = dfaScanForward(dfa1, NODE,1, 0);
      ds = 0; for(int op = DOTSTAR; op <= DOTSTARz; op++){
	 dsb = dfaScanForward(dfa1, op,1, 0);
	 if(dsb && (!ds || dsb < ds) && (!node || dsb < node)) ds = dsb;
      }
         // insert OIE in front of first DOTSTAR check point
      if(ds){
	 memmove(ds + 1, ds, (mp - ds));
	 *ds = OIE;
	 mp++;
      }
   }

   #if DO_HOLDS	// Are there any long strings that have to be in any match?
   	/* STR at start of DFA == HOLDS
	 * HOLDS hops-to-STR	2 bytes
	 * We are adding to the DFA, we have [at least] most of RE_SLOP so
	 *   at 2 bytes, we have room for RE_SLOP/2 (== 25) HOLDS.
	 * If the DFA starts with PREFIX, we'll add HOLDS after it.
	 * 
	 * RE_SEARCH: PREFIX somewhat midigates the needs for HOLDS as we
	 *   should be starting close to a match.
	 * STR at, or close to, the start of the DFA is a better gate keeper
	 *   than HOLDS.
	 * No PREFIX means use any string as RE_SEARCH would have to single
	 *   step. Note that DOTSTAR is not a CLO.
	     ???PACMAN CLOs are cheap.
	 * If PREFIX: a STR after a closure is a good candidate for HOLDS.
	 * !!!If the DFA starts with BOL (^), don't bother with HOLDS???
	     !!!??? what about ^.*hoho? I suspose DOTSTAR is fine
	 */
      #define HOLDS_MAX      4	// the max number of HOLDS I'll use
      #define HOLDS_MIN_STR 10  // min len of string that worth searching for
// if(!nakedOR && str.maxSz >= HOLDS_MIN_STR){ // not one big OR & maybe long STRs
   if(!nakedOR && dfa[1]!=BOL && str.maxSz >= HOLDS_MIN_STR){ // not one big OR & maybe long STRs
      Byte *dfa1 = dfa + 1, *dp, 
           *clo1 = 0, clos[] = { CLO, CLOP, ONE, CLOMN, 0 };
      int   n, z, hops, sz, minSz = 0;
      struct{ Byte *str; int sz, hops; } strs[HOLDS_MAX] = { 0 },
           *smp = strs, *sp;

//    if(*dfa1 == BOL)    dfa1++;	// don't move ^
      if(*dfa1 == PREFIX){ // action starts after PREFIX
	 dfa1 += PFXHEADERSZ + dfa1[1];
	 for(clo1 = 0, n = 0; clos[n]; n++)	// find first closure
	   if( (dp = dfaScanForward(dfa1,clos[n],0,0)) && (clo1==0 || dp < clo1))
	      clo1 = dp;
	 // if PREFIX && clo==0 (no closures), no HOLDS
      }else clo1 = dfa;		// no PREFIX

      if(clo1)
	  // find the HOLDS_MAX longest STRs outside of Nodes
	  // skip if DFA starts with STR
	 for(hops = 0, dp = dfa1; (dp = dfaScanForward(dp,STR,1,0)); ){
	    sz = dp[1]; 
	    if(++hops > 0xfd) break;	// 1 byte worth of index

	    if(hops && dp > clo1 && sz >= HOLDS_MIN_STR && sz > minSz){
	       smp->sz = sz; smp->str = dp; smp->hops = hops;
	       // find smallest slot
	       for(minSz = strs[0].sz, z = HOLDS_MAX, sp = smp = strs; 
		       z--; sp++)
		  if(sp->sz < minSz){ minSz = sp->sz; smp = sp; }
	    }
	    dp += (sz + 2);	// op after STR
	 }//for

      for(n = 0; n < HOLDS_MAX && strs[n].sz; n++){}	// count strings
      if(n){      	// insert HOLDS towards start of DFA
         sz = n<<1;	// space needed for <HOLDS hops>*n
	 memmove(dfa1 + sz, dfa1, (mp - dfa));
	 for(z = n, sp = strs, dp = dfa1; z--; sp++, dp += 2)
	    { dp[0] = HOLDS; dp[1] = sp->hops; }
	 mp += sz;
      }
   }
   #endif	// DO_HOLDS

   *dfaSz = (mp - dfa);		// in case you want to malloc() the dfa
   return 0;
}

    /* Actually convert text to DFA codes.
     * This is called in two places: 
     *  - Above: to compile the entire DFA
     *  - When compiling a closure, I need to look ahead to determine if
     *    PACMAN applies to closure-in-progress (packRat). I do this in
     *    place (I shall not allocate) - just continue compiling using
     *    "safe" assumptions. Which leads to lots of hackery to get enough
     *    info without moving ops past the point of recovery or generating
     *    bogus errors. Basically, restrict code movements to areas past
     *    "real" code (post STAKE).
     */
static char *compile(UChar *p, CompileState *cscape, int justLooking){
   Byte
     *dfa = cscape->dfa,
     *mp  = cscape->mp,	// dfa pointer for STORE
     *sp  = cscape->sp,	// previous op
     *lp,		// start of current op
     *tagLog = cscape->tagLog,   // log of which tags hold data, are open
      bittab[BITBLK] = { 0 };	 // bit table for SET
   int 
      tagi   = cscape->tagi,	// tag stack index
      tagc   = cscape->tagc,	// tag count
      ortagc = cscape->ortagc,	// keep tag count in sync with ORs
      pork   = 0, porkPie,	// justLooking: when is enough enough?
      seed   = 0, n, z, nodal = 0,
      casei  = cscape->casei;
   Tag *tp, *tagstk = cscape->tagstk;
   Str *str = cscape->str;
	// id for OR tree node, unique id for every group
   unsigned nodeId = cscape->nodeId, orCnt = cscape->orCnt;

   for(; *p; p++){
      lp = mp;			// start of next dfa state
      switch(*p){
	 case '.': 		// match any character
	    STORE(ANY); seed = 1;
	    break;
	 case '^':		// match beginning of line: "^..", "..|^.."
	    STORE(BOL); 
	    tagstk[tagi].forks = 2;	// (^)* == infinite loop
	    seed = 1;
	    break;
	 case '$':			// match end of line: "..$", "..$|.."
	    STORE(EOL);
	    tagstk[tagi].forks = 2;	// ($)* == infinite loop
	    seed = 1;
	    break;
	 case '[':			// match a set of characters
	    //??? [\w-] --> wordTable + '-',etc,  \xHH-\xHH
	    if(p[2]==']' && p[1]!='^'){		// [^] --> error
	       // [.] --> CHR . Russ says people do that
	       mp = storeCHR(p[1],mp,str,casei);
	       p += 2;
	       break;
	    }
	    if(*++p == '^'){ STORE(NSET); p++; } else STORE(SET);
	    if(*p == ']') chset(bittab,*p++);	// real bracket, match ']'
	    if(*p == '-') chset(bittab,*p++);	// real dash,    match '-'
 	    while(*p && *p != ']'){	// won't CHSET(0)
	       if(*p == '-' && *(p+1) != '\0' && *(p+1) != ']'){  // [a-z]
		  int c1, c2;
		  p++;
		  c1 = *(p-2);		// 'a'
		  c2 = *p++;		// 'z'
		  if(c1 > c2)		// something like [z-a]
		     BADPAT(dfa,"regExpCompile: Empty set");
		    // remember that 'a' has already been put into bittab
		  while(++c1 <= c2) chset(bittab,c1);	// build bit table
	       }
	    #ifdef EXTEND
	       //else if(*p == '\\' && *(p+1)) { p++; chset(bittab,*p++); }
	       else if(*p == '\\' && *(p+1)){
		  char c = *++p;
		  switch(c){
		     case 'b': c = '\b'; break;
		     case 'n': c = '\n'; break;
		     case 'f': c = '\f'; break;
		     case 'r': c = '\r'; break;
		     case 't': c = '\t'; break;
		  }
		  chset(bittab,c); p++;
	       }
	    #endif
	       else chset(bittab,*p++);
	    } // while
	    if(*p == '\0') BADPAT(dfa,"regExpCompile: Missing ]");
	    if(ISINSET(bittab,'5') && 0==memcmp(bittab,cscape->digitSet,BITBLK)){
	       // [0-9], [1234567890] --> DIGIT
	       mp = lp; STORE(DIGIT);
	       memset(bittab,0,BITBLK);
	    }else // store table and clear for next use
		for(n = 0; n < BITBLK; bittab[n++] = 0) STORE(bittab[n]);
	    seed = 1;
	    break;
	 case '?': z = ONE;  goto clo;	// match none or one
	 case '+': z = CLOP; goto clo;	// match 1 or more
	 case '*': z = CLO;		// match 0 or more of preceding RE
	 clo:
	 {	// TODO?: (x+x+)+y --> xxx*y
	    Byte dotStarz[MAX_PREFIXES];	// .*b  .*[bc]
	    int  pacman, hz;

	    if(p == cscape->p0) BADPAT(dfa,"regExpCompile: Empty closure");
	    n = (*sp==CHR);	// remember this for later

	    switch(*sp){	// some redundancy here for CYA
	       default: BADPAT(dfa,"regExpCompile: Invalid closure");
	       case CHR:   case CHRi:    case ANY:   case SET:     case NSET: 
	       case DIGIT: case N_DIGIT: case SPACE: case N_SPACE:
	       case ALPHA: case N_ALPHA: case EOT:   case EDON:
	          break;
	       case CLO: case CLOP: case ONE:
		  BADPAT(dfa,"regExpCompile: a** not allowed. (?:a*)* is.");
	    }

	    tp = &tagstk[tagi + 1];	// tag we might be in
	    if(justLooking){	// no more recursion
	       /* a+b*a: a* does not visit here, not closed. b* does with
	        *   STAKE at +, past a+ so STAKE won't move.
	        * (a+)?b --> (a+ --> BOT CHR a STAKE folding this into CLOP
	        *   would move STAKE, which causes problems. So, don't
	        *   close, (don't change lp/sp/mp), compile to (a)b which is
	        *   fine for finding b.
	        *   (a+)?b  -+-> (a!)b   -?-> (a+)!b
	        *   (a+)?b+ -+-> (a!)b+  -?-> (a+)!b+  -+-> (a+)?b!
	        * CLO is not definitive, it is not a "complete" suffix so,
	        *   in that case, compile the thing after.
	        * Why not not close anything? Because if b is CLO (*) it is
	        *   not a prefix whereas CLOP (+) is. a*b*a vs a+b*a
	        */
	       if(z==CLO || z==ONE) seed = 0;
	       if((*sp==EOT || *sp==EDON) && cscape->stake > tp->botAddr) break;
	       pacman    = 0;	// normally set by packRat
	       *dotStarz = 0;
	    }else{	// compile b to determine PACMAN
	       char *s;
	       cscape->mp     = mp;   cscape->sp = sp;
	       cscape->tagi   = tagi;
	       cscape->tagc   = tagc;
	       cscape->ortagc = ortagc;
	       cscape->nodeId = nodeId; cscape->orCnt = orCnt;
	       cscape->casei  = casei;
	       pacman = packRat(p,sp,tp,dotStarz,cscape, &s);	// recursion
	       if(s) return s;
	       // packRat saves/mangles/restores tags
	    }

	    if(*sp==EOT || *sp==EDON){
//!!!??? if cosmetic && one op, don't wrap: (?:a)* --> a*
//what is (a*)*? sure can be slow  isn't that just a** == i don't like that?
	       // CLO/CLOP/ONE BOT flags sz: 4 bytes
	       // Flags: 1 (PACMAN), 2 (wide), 4 (sets tags)
	       //	 8 (2 bytes of size)   see CLO_ flags
	       // (abc)* --> CLO BOT 11 0       BOT 1     CHR a CHR b CHR c EOT 1 END
	       // (a*c)* --> CLO BOT 12 1       BOT 1 CLO CHR a END CHR c   EOT 1 END
	       // (a|b)* --> CLO BOT 14 1  NODE BOT 1 CHR a AORB 1 0 CHR b EOT 1 EDON END
	       int sz, flags = pacman;

	       // forks bits: 1 (actually forks), 2 (do not close this)
	       // NODE always forks but is a special case
	    #if PAYLOAD
	       if((tp->forks & 2) || (tp->forks && *sp!=EDON))
	    #else
	       if(tp->forks && !justLooking)
	    #endif
	          BADPAT(dfa,"regExpCompile: Invalid () closure: eg (.*b)*, (a|(b|c))* (nested |)");

	       lp = tp->botAddr;	// lp --> BOT or NODE BOT
//!!!!botAddr can get clobbered   how?????
	       /* tp->botAddr/orAddr shift right (by hz) but they will not
	        * used as chr-->str has happened by this point.
	        */
//???  (.)* --> DOTSTAR? or just say no? (?:.)*

	       sz = mp - lp;	// alt: call dfaScanForward() at runtime, ick
	       if(sz > 0xfe) BADPAT(dfa,"regExpCompile: (a)*: a too long");
	       
	       /* Are any of the tags in this tag ("(((a)))*" vs "(?:((a)))*")
	        * "real" (not cosmetic)? In (?:(?:(a+)b)+c)+d / abcaabcd
	        * dfaScanForward would would miss this as it would not look
	        * in nested CLOs.
	        */
	       if(tp->hast)    flags |= CLO_TAGS;
	       if(*sp == EDON) flags |= (tp->forks ? CLO_VWIDTH : 0);
	       else	       flags |= (tp->vwidth && !pacman)<<1; // VWIDTH

	       hz = 4;
	       memmove(lp + hz, lp, sz);  // open hole for CLO BOT flags sz
	       sp = mp + hz; mp = lp; 
	       STORE(z); STORE(BOT); STORE(flags);
	       STORE(sz + 1);	// sz == dfa (being closed) len + 1
	       mp = sp;  STORE(END);
	    }else{	// sp --> a* <-- mp  --> CLO CHR a END
	       Byte bz = dotStarz[0], bc = dotStarz[1];	// from packRat()

	       lp = sp;		// previous opcode
	       if(z==CLOP && *sp==ANY)  // ".+" --> "..*" : special case
		  { z = CLO; STORE(ANY); lp++; }
	       // Remember: we just did .+ --> ..* so + gets DOTSTAR for free
//!!!??? what does DOTSTAR DOTSTAR[b] mean? same as DOTSTAR? if so, important to cunch
	       if(!bz && !pacman && z==CLO && *sp==ANY)	// ".*.", ".*\w"
		  { mp--; STORE(DOTSTAR); if(!nodal) cscape->oie = 1; }
	       else if(bz && z==CLO){
		  // packRat special cases ".*b" & ".?b", won't PACMAN
		  if(!nodal) cscape->oie = 1;
		  mp--;		// mp==sp,  .*b, (.*)b --> ANY STAKE CHR/EOT
		  // we are post packRat, which has left code for us to look at
		  // ANY STAKE CHR or ANY STAKE (eg)EOT|AORB won't see STR
		  if(bz==1){	// ".*b", ".*(b)"
		     if(sp[2]==CHR){ STORE(DOTSTARb); STORE(0);  } // CHR or STR
		     else	   { STORE(DOTSTARb); STORE(bc); } // (.*)a
		  }
		  else{	// ".*[abc]", ".*\d", ".*(a|b)" --> DOTSTARz 3 abc\0
		     STORE(DOTSTARz); 
		     bz++; memcpy(mp,dotStarz,bz); mp += bz;
		     STORE(0);
		  }
	       }else{	// a* --> [PACMAN] CLO CHR a END
		  hz = 1 + pacman;
		  memmove(lp + hz, lp, mp - lp);	// open hole for CLO
		  sp = mp + hz; mp = lp; 
		  if(pacman) STORE(PACMAN);
		  STORE(z); mp = sp; STORE(END);
	       }
	    }

	    tagstk[tagi].forks |= !pacman;	// if we are actually in a tag
	    tagstk[tagi].vwidth = 1;		// (tag)* is varible width

	    // lp ?--> CLO|CLOP|ONE CHR a END
	    // pack strings? "ab*" --> CHR a CHR b --> CHR a CLO CHR b END
	    if(n){	// multi op op messes with check at end of switch
	       str->sz--;	// "123456+" --> STR(12345) CLOP 6
	       lp = chr2str(lp,mp, str, 1, tagi,tagstk); // --> CLO|CLOP|ONE
	       mp = str->mp;
	    }
	    sp = lp;	// CLO|CLOP|ONE
	    // leave lp & sp pointing to CLO|CLOP|ONE so can check for **
	    // and want them pointing to vaild non CHR ops
	    break;
         }
	 case '{':	// {M,N}, {N}, {,N}, {M,}  invalid form --> CHR {
	 {
	    // {1,1} --> noop. {1,} --> CLOP. Somebody did this
// {0,} --> CLO, the VM does this but it is extra overhead
	    char *tags[2 * RE_MAX_TAG];
	    int   M = 0, N = 0, pacman = 0, hz;
	    Byte  mndfa[] = { // RegExp(0''{(?:(\d+)|(\d*),(\d*))}') eat dogfood
	      0,CHR,'{',NODE,BOT,1,PACMAN,CLOP,DIGIT,END,EOT,1,  AORB,0,0,
		 	     BOT,1,PACMAN,CLO, DIGIT,END,EOT,1,  CHR,',',
	                     BOT,2,PACMAN,CLO, DIGIT,END,EOT,2,
			EDON,
		CHR,'}',END };
	    	
	    z = 0;
	    if(regExpMatch(mndfa,(char *)p,tags,0,0)){
	       // {,} z==0, {m,} z==1, {,n} z==2, {m,n} z==3, {n} z==4
	       // PCRE:2: {,n} --> chrs
	       char **eopat = EOPAT(tags); // atoi stops at [^0-9]
	       if(tags[1]!=eopat[1])     { M = atoi(tags[1]); z = 1; }
	       if(!tags[2])		 { N = M;	      z = 4; } // {n}
	       else if(tags[2]!=eopat[2]){ N = atoi(tags[2]); z|= 2; }
	       if(z==0){ mp = storeCHR('{',mp,str,0); break;	     } // {,}

	       switch(*sp){	// some redundancy here for CYA
		  default: BADPAT(dfa,"regExpCompile: Invalid {} closure");
		  case CHR:   case CHRi:    case ANY:   case SET:     case NSET: 
		  case DIGIT: case N_DIGIT: case SPACE: case N_SPACE:
		  case ALPHA: case N_ALPHA: case EOT: //case EDON:
		     break;
		  case CLOMN:	// too much work and adding (?:) isn't
		     /* [0-9a-f]{3}{1,2} --> (?:[0-9a-f]{3}){1,2}
		      * {}{} should be OK but *nobody* likes to see CLOMN
		      * CLOMN BOT: stake moves, dfaDump, op_CLOMN choke &
		      * probably dfaScanForward too.
		      */
		     BADPAT(dfa,"regExpCompile: {}{} --> (?:{}){}");
	       }

	       p  = (UChar *)eopat[0] - 1;	// '}'
	       tp = &tagstk[tagi + 1];
	       if(justLooking){
		  if(M==0) seed = 0;
		  if((*sp==EOT || *sp==EDON) && cscape->stake > tp->botAddr) break;
		  pacman = 0;		// no more recursion
	       }else{
		  char *s;
		  cscape->mp	 = mp;   cscape->sp = sp;
		  cscape->tagi   = tagi;
		  cscape->tagc   = tagc;
		  cscape->ortagc = ortagc;
		  cscape->nodeId = nodeId; cscape->orCnt = orCnt;
		  cscape->casei  = casei;
		  pacman = packRat(p,sp,tp,0,cscape, &s);
		  if(s) return s;
	       }

	       if(M!=N || z==1){// {n}(4) & {n,n}(3) don't fork(), {0,}(1) does
		  tagstk[tagi].forks |= !pacman; // if we are actually in a tag
		  tagstk[tagi].vwidth = 1;	 // a{2,3} 
	       }else pacman = 0;	// {n}: fixed width match
	    }else{
	       mp = storeCHR('{',mp,str,0);   // context matters
	       break;			     // not CLOMN, just text
	    }
	    if(M>0xff || N>0xff || (M>N && N))
	       BADPAT(dfa,"regExpCompile: {m,n}: m <= n < 256");
	    if((M==0 && N==0) && z>1)  // {,0}(z==2), {0,0}(z==3), {0}(z==4)
	       BADPAT(dfa,"regExpCompile: {0} & {0,0}: Invalid");
	    
//??? .{0,} --> DOTSTAR?
	    n  = (*sp==CHR);	// remember this for later
	    lp = sp;		// previous opcode

	    if(*sp==EOT || *sp==EDON){	// EDON "in progress"
	       // CLOMN M N BOT flags sz: 6 bytes, flags as above
	       // Same as CLO with addition of M & N
	       //(a){1,2}  -->CLOMN 1 2 BOT  7 0   BOT 1 CHR a EOT 1 END
	       //(a*b){1,2}-->CLOMN 1 2 BOT 11 1   BOT 1 CLO CHR a END CHR b EOT 1 END
	       int sz, flags = pacman;

	       if(tp->forks && !justLooking)
		  BADPAT(dfa,"regExpCompile: Invalid {} closure: eg (.*a){m,n}, (a|b){m,n}");

	       if(!justLooking && (M>1 || N)){
		  // (a*){2,}b  fails to match aaab if a is PACMAN.
		  // {0,} & {1,} work (ie *,+,?) but not {m,n}
		  // a closure in the tail position is a prolem
		  // !!!??? how to do this with tag?  ((b*|c)){2,}
		  Byte *clo = 0;
		  *mp = END; dfaScanForward(tp->botAddr,END,1,&clo);
	       	  if(clo)	// there is a closure in the tail position
		     // (a{2}){3,4} OK
		     if(!(*clo==CLOMN && clo[1] && clo[1] == clo[2]))
			BADPAT(dfa,"regExpCompile: Invalid {} closure: eg (a+){2,} OK: (a+b){2,}");
	       }

	       lp = tp->botAddr;
	       sz = mp - lp;
	       if(sz > 0xfe) BADPAT(dfa,"regExpCompile: (a){m,n}: a too long");

	       if(tp->hast)    flags |= CLO_TAGS;
	       if(*sp == EDON) flags |= (tp->forks ? CLO_VWIDTH : 0);
	       else	       flags |= (tp->vwidth && !pacman)<<1;

	       hz = 6;
	       memmove(lp + hz, lp, sz); // open hole for CLOMN M N BOT flags sz
	       sp = mp + hz; mp = lp; 
	       STORE(CLOMN); STORE(M);     STORE(N); 
	       STORE(BOT);   STORE(flags); STORE(sz + 1);
	       mp = sp;      STORE(END);
	    }else{	// a{1,2} --> CLOMN 1 2 CHR a END
	       hz = 3 + pacman;
	       memmove(lp + hz, lp, mp - lp);  // open hole for CLOMN M N
	       sp = mp + hz; mp = lp;
	       if(pacman) STORE(PACMAN);
	       STORE(CLOMN); STORE(M); STORE(N);
	       mp = sp; STORE(END);	// END of CLOMN
	    }

	    // lp --> CLOMN m n CHR a END
	       // pack strings? "ab{3,4}" --> CHR a CHR b --> 
	       //			      CHR a CLOMN 3 4 CHR b END
	    if(n){	// multi op op messes with check at end of switch
	       str->sz--;	// "123456+" --> STR(12345) CLOP 6
	       lp = chr2str(lp,mp, str, 1, tagi,tagstk); // --> CLOMN
	       mp = str->mp;
	    }
	    sp = lp;	// CLOMN
	    // leave lp & sp pointing to CLOMN so can check for **
	    // and want them pointing to vaild non CHR ops
	    break;
	 }
	 case '(':	// "(?:" == non-capturing group, ie no tag
	    // (?i) --> case-insensitive mode, (?-i) to turn off
	    //   PCRC: only as singltons eg (?i)(?-i)
	    // TODO: (?#comment)
	    z = 0;
	    if(p[1]=='?'){	// ?:  ?i  ?-1
	       if(p[2]==':'){ p += 2; z = 1; }	// ?:  --> non-capturing group
	       else if(0==strncmp((char *)p,"(?i)",4))
		  { p += 3; casei = 1; break; }	// ?i  --> case insensitive
	       else if(0==strncmp((char *)p,"(?-i)",5))
		  { p += 4; casei = 0; break; }	// ?-i --> case sensitive
	       else BADPAT(dfa,"regExpCompile: \"(?_\" : Unknow option. Use (\\?");
	    }
	    if(cscape->flags & RE_ALL_TAGS_COSMETIC) z = 1;
	    if(ortagc){ tagc = ortagc; ortagc = 0; }
	    if(tagc < RE_MAX_TAG && tagi < (COSMO_TAGS - 1)){
	       nodeId++;  // I *might* worry about overflow with 16 bit ints
	       // justLooking: tag *might* be node, won't know until ')'
	       if(!pork){ pork = 1; porkPie = nodeId; }
	       tp = &tagstk[++tagi];		// assume new node
	       memset(tp,0,sizeof(Tag));
	       tp->tagc = tagc; tp->botAddr = mp; tp->nodeId = nodeId; 
	       tp->cosmetic = z;
	       if(!z){ STORE(BOT); STORE(tagc++); }	// tag is now open
	       else *mp = BOT;		// fake op for test at end of switch
	    }
	    else BADPAT(dfa,"regExpCompile: Too many () or (?:) pairs");
	    break;
	 case ')':
	    // "(a|b|)" will match ""
	    if(*sp==BOT) BADPAT(dfa,"regExpCompile: Null pattern inside ()");
	      // "a)" --> <CHR a EOT n> or <CHR a EOT n EDON>
	    if(*sp==CHR){  // multi op op messes with check at end of switch
	       chr2str(mp,mp, str, 0, tagi,tagstk);	// lp == mp
	       lp = mp = str->mp;
	    }
	    if(tagi > 0){
	       tp = &tagstk[tagi--]; n = tp->tagc;
	       if(!tp->cosmetic){ 
		  STORE(EOT); STORE(n);
		  tagLog[n] = 1;	// tag now holds data
		  tp->hast  = 1;	// tag is real (not cosmetic)
	       }
	       else{ *mp = EOT; mp[1] = 99; } // fake op for "(?:)*", 99 for debugging

	       if(tp->hasOR && *sp==AORB) tp->forks |= 2;	// (a|) --> 2
	    }
	    else BADPAT(dfa,"regExpCompile: Unmatched )");

	    if(tagi){	// child back propagates *?+{} : ((a*)), (a(b*c))+
	       Tag *tp_1 = (tp - 1);
	       if(tp->forks)  tp_1->forks  = tp->forks;
	       if(tp->vwidth) tp_1->vwidth = 1;
	       if(tp->hast)   tp_1->hast   = 1;
	       if(tp->hasOR)  tp_1->forks  = 1;	// (a|(b|c))*, nested OR
	    }
	       
	    nodeId = tagstk[tagi].nodeId;	// restore nodeId
	    tp     = &tagstk[tagi + 1];
	    if(tp->hasOR){	// dfa --> EOT n EDON
	       Byte *sav;

	       STORE(EDON);  //!!! packrat: reduce (a|b)a to aa
	       if(!(justLooking &&	// (a*|b): Don't move STAKE
		    cscape->stake > tp->botAddr)){
	          sav = mp + 1;
		  mp  = tp->botAddr;	 // botAddr: put NODE before BOT
		  memmove(mp + 1, mp, sav - mp);  // open hole for NODE
		  STORE(NODE);	// using mp
		  sp = lp + 1;	// point to EOT, EDON if cosmetic
		  mp = sav;	// after EDON
		  lp = mp - 1;	// point to EDON
	       }
	    }
	    ortagc = 0;
	    if(pork && porkPie==tp->nodeId) pork = 0;	// now we know
	    break;
	 case '|':	// --> AORB tags hops  3 bytes
	    // need to know if tags set in Node, need clause count/nodeID
	    // todo: a|b|c|d == [a-d]
	    // Bad: "|","a|","|b" "(|)*"  OK: "(|)","(a|)","(|b)","(||b)","(||)"
	    if(p==cscape->p0 || !p[1]) BADPAT(dfa,"regExpCompile: Empty |, (|) OK");
	    tp = &tagstk[tagi];	// current OR level
	    nodal = 1;		// a top level OR has been sighted
	    /* justLooking: if a is in node, b can't also be in node so this
	     * node doesn't count. Also ignore nested tags/nodes.
	     */
	    if(!pork){ pork = 1; porkPie = tp->nodeId; } // a|b has no tag
	    pork = 2; //!!!???????????
	    switch(*sp){  // "$|" OK
	       case BOL: case BOW:	// ^|, \<|	????? why not?
		  BADPAT(dfa,"regExpCompile: Invalid |");
		  break;
	       case AORB: case BOT:      // (|, ||  what does (a||b)+ match? PCRE is confusion
		  tp->forks |= 2; break; // fake empty section, bad?: (|b)*
	    }
	    orCnt++;
	    //tp->forks= 1;  // always, let ')' set. Breaks things if set here
	    tp->vwidth = 1;  // almost always except a|b, a|bc is
	       // if previous OR at this level, link to here
	    if(tp->orAddr && (tp->nodeId == nodeId)){
	       n = (orCnt - tp->orCnt);  // # hops to here
	       //if(n > 0xfe) BADPAT(dfa,"regExpCompile: too many sub |s");
	       if(n > 0xfd) n = 0xff;	// I don't acutally rely on hop count
	       *(tp->orAddr) = n;
	    }

	       // I'm now the previous OR, fill out info for next OR
	    tp->orAddr = mp + 2;
	    tp->orCnt  = orCnt; tp->hasOR = 1;

	       // is this tag in play? if so, let doNode and op_AORB know
	    if(tp->cosmetic){ n = 0; ortagc = tp->tagc; }
	    else{
	       n      = tp->tagc;	// < RE_MAX_TAG
	       ortagc = n + 1;
	       memset(tagLog + ortagc, 0, RE_MAX_TAG - ortagc);  // GC tags
	       // don't have to sweat ?->hast - doNodeGlider doesn't care
	    }
		// Store (AORB, open? tags, link to next AORB in node)
		// will update link at next sibling AORB
	        // Storing orCnt is not necessary, historical, yes/no OK
	    STORE(AORB); STORE(n); STORE(0);

	    if(tagi==0) cscape->nakedOR = 1;	// we'll deal with this in post
	    break;
	 case '\\':		// backrefs, word transitions, space, etc
	    switch(*++p){
	       case '\0': BADPAT(dfa,"regExpCompile: Bad quote");
	       case '<':  
	         STORE(BOW); 
		 tagstk[tagi].forks = 2;	// (\<)* == infinite loop
		 break;
	       case '>':
		  if(*sp == BOW)
		     BADPAT(dfa,"regExpCompile: Null pattern inside \\<\\>");
		  STORE(EOW);
		  tagstk[tagi].forks = 2;	// (\>)* == infinite loop
		  break;
	       case '1': case '2': case '3': case '4': case '5': case '6': 
	       case '7': case '8': case '9':
		  // TODO: .*\1 --> DOTSTARb REF, in post?
		  // flag DOTSTAR followed by ref as performance killer
		  if(cscape->flags & RE_NO_REFS)
		     BADPAT(dfa,"regExpCompile: References have been disabled");
		  n = *p - '0';
		  if(!tagLog[n]) // !!!would be nice to know if tag is open
		     BADPAT(dfa,"regExpCompile: Reference not in scope");
		  STORE(REF); STORE(n);
		  *dfa |= DFAF_HAS_REFS;	// DFA flag: has REFs
		  break;
	       case 's': STORE(SPACE);	 break;
	       case 'S': STORE(N_SPACE); break;
	       case 'w': STORE(ALPHA);	 break;
	       case 'W': STORE(N_ALPHA); break;
	       case 'd': STORE(DIGIT);	 break;
	       case 'D': STORE(N_DIGIT); break;
	    #if 0
	       case 'x':	    // \xdd  two hex digits
		  n = 0;
		  if(*++p){	// h\0 or hh or abc
		     char *ptr, buf[5] = { p[0], p[1], 0 };
		     p++;
		     n = strtol(buf,&ptr,16);	// don't parse \x123
		     if(n && 2!=(ptr - buf)) n = 0;	// \xa\0, \x1x
		  }
		  if(!n) BADPAT(dfa,"regExpCompile: \\xHH, \\x00 is bad");

		  mp = storeCHR(n,mp,str,0);
		  break;
            #endif
	    #ifdef EXTEND
	       case 'b': mp = storeCHR('\b',mp,str,0); break;
	       case 'e': mp = storeCHR('\e',mp,str,0); break;
	       case 'f': mp = storeCHR('\f',mp,str,0); break;
	       case 'n': mp = storeCHR('\n',mp,str,0); break;
	       case 'r': mp = storeCHR('\r',mp,str,0); break;
	       case 't': mp = storeCHR('\t',mp,str,0); break;
	    #endif
	       default:  mp = storeCHR(*p,  mp,str,casei); break;  // \a
	    } // \ switch
	    seed = 1;
	    break;
	 default:
	    mp = storeCHR(*p,mp,str,casei);   // an ordinary character
	    seed = 1;
	    break;
      }// switch

      // see if we can convert a sequence of CHRs to a STR
      if(*sp==CHR){
      	 if(*lp!=CHR){  // CHR a !CHR, ASSUMES *lp is valid, ie wrote op
	    lp = chr2str(lp,mp, str, 1, tagi,tagstk);
	    mp = str->mp;
	 }else	// if CHR a CHR b ... CHR z > 1 byte, split up
	    if(*lp==CHR && str->sz >= 250){  // chop long strings to Byte sized
	       // !!add additional check to pack if close to endDFA
	       /*        CHR a CHR b CHR c __  split at >=3, p=="defghi..."
	        * str.mp/         lp/   mp/
	        *        STR 3 a b c __
	        *     lp/         mp/
	        */
	       lp = chr2str(lp,mp, str, 0, tagi,tagstk);
	       mp = str->mp;
	    }
      }// CHR to STR

      sp = lp;		// start of previous state/op

      if(mp > cscape->endDFA) BADPAT(dfa,"regExpCompile: Expression too long)");

      if(justLooking){
	 if(pork == 2) seed = 0;	// in a OR clause
	 // we have seed whatever b will be? Not if a*b* p=='b' or in OR
	 if(seed && !pork && !strchr("*+?{",p[1])) break;
      }
   }// for

   /* "abc" --> STR(3)abc
    * if justLooking, likely just part way through string (hit seed), don't
    * compress as that can move STAKE: colou?r   lookahead starts post ? (at
    * "r"), colou?r --> colour
    */
   if(!justLooking && *sp==CHR){
      chr2str(mp,mp, str, 0, 0,tagstk);
      mp = str->mp;
   }

   cscape->tagi = tagi;
   cscape->mp   = mp;

   if(justLooking && pork == 2) STORE(EDON); // a*|bcd: terminate tagless Node
   *mp = END;	// because I'll be calling dfaScanForward/dfaDump

   return 0;
}

    // Store one CHR that may convert to STRing
static UChar *storeCHR(char c, Byte *mp, Str *str, int casei){
   if(casei && toupper(c) != tolower(c)){  // assumes only [a-zA-Z] change
      STORE(CHRi); STORE(tolower(c));	   // I *think* UTF-8 is OK here
      return mp;
   }
   // save consecutive CHRs so I can compress them into a STR
   if(str->sz == 0){ str->mp = mp; }
   str->string[str->sz++] = c;

   STORE(CHR); STORE(c);
   return mp;
}

   // ab --> CHR a CHR b CHR c 	6 bytes
   //    --> STR 2 abc\0	6 bytes  (still deciding len only, no \0)
   // 1234567890 --> CHR 1 CHR 2 ... CHR 0  20 bytes
   //            --> STR 11 1234567890\0    13 bytes\
   // 1 byte length, longer strings are split into multiple STRs else where
   // Returns: lp, str.mp
   /* Before:
    *          CHR a CHR b CHR c ANY __
    *  str->mp/               lp/ mp/
    * After (moveOp):
    *          STR 3 a b c ANY __
    *              dp-->lp/    \str->mp
    * Before:
    *          CHR a CHR b CHR c __
    *  str->mp/         lp/   mp/
    * After (moveOp == 0, lp ignored):
    *          STR 3 a b c __
    *  dp-->lp/            \str->mp
    *  
    * Size reduction for n (>=3) characters: 2n - (n + 3)
    * Str buffer can hold 255 characters, code upstairs handles overflow so
    *   I don't have to worry about that here.
    */
   /* Doing a post process with dfaScanForward and CHR counting would be
    * simpler (much less convoluted) but I'd also have to "garbage" collect
    * in the [unlikely] event I ran into the end of allocated DFA space.
    * Here, converting on the fly, I still have the same issue, but it is
    * much closer to the limit, so I'm pretending not to care.
    */
static Byte *chr2str(
   UChar *lp, Byte *mp, Str *str, int moveOp, int tagi, Tag *tagstk)
{
   int   sz = str->sz;	// strlen - \0
   Byte *dp = str->mp, *chr = dp;	// first CHR

   if(sz < 5){	// Too small to bother with. Min 3 (useful for testing)
      str->sz = 0;	// reset for next string
      str->mp = mp;
      return lp;	// no-op
   }

   #if ANDTHENULL
     str->string[sz++] = '\0';	// include \0 in size
   #endif

   if(sz > str->maxSz) str->maxSz = sz;		// track for HOLDS

      /* Convert CHRs to STR. One byte for length.
       * sp: begining of previous op, lp: begining of op, mp: end of op
       * str->mp: CHR, dp --> op after STR
       */
   dp[0] = STR; dp[1] = sz; memcpy(&dp[2],str->string,sz);
   if(moveOp && lp!=mp){	// lp==mp == no op to move, "(?:"
      dp += (2 + sz);
      sz  = mp - lp;		// bytes of current op
      memmove(dp,lp,sz);	// slide current op
      str->mp    = dp + sz;
   }else str->mp = dp + sz + 2;

   str->sz = 0;		// reset for next string

     /* Adjust tag stack: abc|123|xyz
      *	  CHR a CHR b CHR c OR 0 0 CHR 1 CHR 2  lp --> OR  mp --> CHR 1
      *	  --> <pack> --> STR abc OR 1 ..
      *   ie pack moves OR, which will be updated at next OR
      *	  --> STR abc OR 0 _1_ STR 123 OR 1 .. (updated previous OR)
      *	Ditto for botAddr as post pack, it may be used to insert NODE or CLO:
      *	  abc(123|xyz) -->
      *	        STR abc BOT 1 <moved BOT 1> STR 123 OR 1 0 STR xyz EOT 1
      *	    insert NODE in front of BOT 1 (ie need to know where BOT 1 is)
      *	    --> STR abc NODE BOT 1 STR 123 OR 1 0 STR xyz EOT 1 EDON
      */
   {  
      Tag *tp;
      int  n;

      sz = mp - str->mp;
      for(n = 0, tp = &tagstk[n]; n <= tagi; tp++, n++){
	 if(tp->orAddr  > chr) tp->orAddr  -= sz;
	 if(tp->botAddr > chr) tp->botAddr -= sz;
      }
   }

   return dp;
}

   /* Look for prefix character(s). This is for RE_SEARCH: we can memchr()
    *   to start points rather than character at a time. memchr has magic
    *   (muti character CPU instuctions) to give it wings.
    * Collect all prefix characters into a SET.
    * Examine the DFA only until a "character" is seen.
    * Examples:
    *   -"abc": Prefix of [a]
    *   -"RE starts with string": Use strstr instead of memchr
    *   -(a|ab|abc) --> a(|b|bc): Prefix of [a]
    *   -(a|b|c+): Prefix of [abc]
    *   -\d, [0-9] : 10 prefix characters: [0123456789]
    *   -a*, (a*) --> [a.] == [] : "a" does not need to be in the search
    *     text which means it can not be an anchor.
    *   -a+ --> [a]
    *   -a*b --> [ab] : "a" may or may not be in search text but "b" has
    *     to be. So "a" can be a maybe anchor in conjuction with "b".
    *    In general, closures have to be "anchored" to be a prefix.
    * Or: we are looking for suffixes: In a*b, can a* PACMAN?
    *   Pretty much the same, a suffix is the following prefix.
    *   Diff: CLO is not a prefix (a* --> []) but can be part of a suffix:
    *   Note: a*b+ is split at * == (a)(b+) when looking for pre/suffix
    *   -a*(b*|c)d -a-> [a] [bcd], ie a* stops at b, c or d and if a is none
    *     those, PACMAN: consume "a" while looking at "a" knowing that the
    *     stopping point is the only valid starting point for (b*|c)d.
    *   -(a*)*[bc]   (a*)+[bc] (a+)*[bc]  --> [a][bc] (twice)
    *   -!!! (a*){2,}[bc] --> [a][bc] BUT does NOT match aaab
    *     PCRE --> [0,4] ""
    *   Have to keep looking until the first "solid character" after
    *     consecutive CLOs.
    *   EOL==END
    * Input:
    *   bitTable: zero'd set that will be filled in
    *   suffix: 0 (no CLO), 1 (looking for PREFIX), 
    *           2+ (looking for prefix or suffix in a*b)
    * Returns: 0: no prefix
    */
static int _hooverPrefix(
   Byte *dfa, Byte bitTable[BITBLK], int suffix, 
   int *str, int *end, int *clod)
{
   int  n, z = 0, clo = 0, cloSz;

   if(clod) *clod = 0;

doitagain:
   for(; *dfa==EOT; dfa += BOTSZ) {}	// for packRat(): ))))))b
   for(; ; dfa++)
     if(*dfa==BOT)	 dfa++;		// (((((a
     else if(*dfa!=PACMAN) break;
   if(*dfa==END || *dfa==EOL){
      if(clo){			// (ab)*c  -->END CHR c, (ab)*$ --> END EOL
      	 if(suffix==1) return 0;	// closure not terminated by anchor
	 return z;
      }
      if(end) *end = 1;
      return 0;
   }
   clo = 0; cloSz = ANYSKIP;

premore:
   switch(*dfa){
      default: z = clo = 0; break;	// eg a*b*. or (a*)(b*)\1
      //case REF:	// this is the same as . : (a*)\1 --> [a][a]
      //case END: case EOL: covered above
      case CHR: chset(bitTable,dfa[1]);	z = 1; cloSz = CHRSKIP; break;
      case CHRi:
      {
	 int up = toupper(dfa[1]), down = tolower(up);
	 if(up != down){
	    chset(bitTable,up);	chset(bitTable,down);
	    z = 2;
	 }else{ chset(bitTable,down); z = 1; }
      }
      cloSz = CHRSKIP;
      break;
      case STR: chset(bitTable,dfa[2]); *str = z = 1; cloSz = dfa[1];  break;
      case DIGIT:
	 #if MAXCHR==256
	 bitTable[6] = 0xff; bitTable[7] |= 0x3;	// MAXCHR==256
	 #else
	 for(n = 0; n<10; n++) chset(bitTable, n + '0');
	 #endif
	 z = 10;
	 break;
      case N_DIGIT:
	 for(z = 0; z < MAXCHR; z++) if(!isdigit(z))     CHSET(bitTable,z);
	 break;
      case SET:
	 dfa++;
	 for(z = 0; z < MAXCHR; z++) if(ISINSET(dfa,z))  CHSET(bitTable,z);
	 cloSz = SETSKIP;
	 break;
      case NSET:	    
	 dfa++;
	 for(z = 0; z < MAXCHR; z++) if(!ISINSET(dfa,z)) CHSET(bitTable,z);
	 cloSz = SETSKIP;
	 break;
      case SPACE:	// space, '\f', '\n', '\r', '\t', vertical tab
	 for(z = 0; z < MAXCHR; z++) if(isspace(z))	 CHSET(bitTable,z);
	 break;
      case N_SPACE:
	 for(z = 0; z < MAXCHR; z++) if(!isspace(z))	 CHSET(bitTable,z);
	 break;
      case ALPHA:   //case BOW: ???
	 for(z = 0; z < MAXCHR; z++) if(IS_WORD(z))	 CHSET(bitTable,z);
	 break;
      case N_ALPHA: //case EOW: ???
	 for(z = 0; z < MAXCHR; z++) if(!IS_WORD(z))	 CHSET(bitTable,z);
	 break;
      case CLO: case ONE:	// CLO, ONE, {0,} can *not* be PREFIX
	 //   except: (a*b)+c --> PREFIX is [ab] 
	 // but they *can* *sometimes* be suffixes
	 //   a+b? --> [a] [b$]   a+b?c -a-> [a] [bc] -b-> [b] [c]
	 //   a+(c*d) -a-> [a] [cd] -c-> [c] [d]
	 //   a*b?c* -a-> [a] [bc]  -b-> [b] [c]  -*-> [c] [$]
	 //   (a*)(b{0,4}|c)X  -*-> [a][Xbc]  -{}-> [b][Xc]
	 if(suffix) clo = 1;
	 else	    break;
	 //fallthrough
      case CLOP:
      clipClop:
	 if(dfa[1]!=BOT){ dfa++; goto premore; }	// a*b*
	 cloSz = dfa[3]; dfa += CLOHEADERSZ;
	 if(*dfa!=NODE){		// a*(b)*a, a*(?:b)*a, a*(b)*(c)*a
	    z = _hooverPrefix(dfa,bitTable,suffix,str,end,&n); // <= COSMO_TAGS
	    clo |= n;	// if a closure was seen, more info needed
	    break;
	 }
	 goto knowNode;				// a*(b|c)*
      case CLOMN:
	 if(dfa[1]==0){		// M==0 == CLO
	    if(suffix) clo = 1;
	    else       break;
	 }
	 dfa += 2;		// where CLO would be
	 goto clipClop;
      case NODE:
      knowNode:
      {
	 Byte *nextOR = dfaScanForward(++dfa,AORB,1,0);
	 int   clod, clobber = 0;
	 z = 1;
	 if((*dfa == BOT && dfa[2] == AORB) ||		// (|b) 
	     *dfa == AORB){ z = 0; goto done; }		// (?:|b)
	 while(1){
	    n = _hooverPrefix(dfa,bitTable,suffix,str,end,&clod);
	    if(!n){ z = 0; goto done; }	// this clause no prefix --> OR has none
	    clobber |= clod;
	    if(!nextOR) break;
	    dfa      = nextOR;
	    if(dfa[ORSZ] == AORB){ z = 0; goto done; }  // (a||b)
	    nextOR   = dfa[2] ? dfaScanForward(dfa + ORSZ,AORB,1,0) : 0;
	    dfa     += ORSZ;		// op after OR
	    if((*dfa == EOT && dfa[2] == EDON) ||	// (a|)
	        *dfa == EDON){ z = 0; goto done; }	// (?:a|)
	 }//while
	 if(clo || clobber){
	    dfa = dfaScanForward(dfa,EDON,1,0);
	    cloSz = clo ? 2 : // (a|b)*c, (a|b*)*c --> skip over EDON/END
	    		  1;  // (a|b*)c --> skip over EDON
	    clo |= clobber;   // child clo means clo
         }
      done: ;
      }
         *str = 0;
         break;
      case AORB: case EDON: if(clod) *clod = 1;	break;	// if clo
   }//switch

   if(clo){ dfa += cloSz; goto doitagain; }
   return z;
}

static Byte *hooverPrefix(Byte *dfa, Byte *mp){
   Byte *dp, prefixes[MAX_PREFIXES + 1], pset[BITBLK] = { 0 };
   int  c,n,sz, str = 0;

   // is re anchored? if so, no prefix
   for(dp = dfa + 1; *dp==BOT; dp += BOTSZ) {}  // ((((^ but not ((^a|b))
   if(*dp==BOL)		// ^abc
      { pinned: *dfa |= DFAF_PINNED; return mp; }
   if(*dp==ANY) dp++;	// .+ --> .<clo> and I want to look at <clo>
   if(*dp==DOTSTAR || *dp==DOTSTARb || *dp==DOTSTARz)
      goto pinned;				// ".*abc", ".+abc", ".*[ab]"
   if(*dp==CLO && dp[1]==ANY) goto pinned;	// ".*\w", ".+\w"
   
   if(_hooverPrefix(++dfa,pset,1,&str,0,0)){
      DEBUGCODE( printf("PSET ["); for(n = 0; n < MAXCHR; n++) if(ISINSET(pset,n)) printf("%c",n); printf("]\n"); )
      for(c = 0, n = 0; c < MAXCHR && n <= MAX_PREFIXES; c++)
         if(ISINSET(pset,c)) prefixes[n++] = c;  // overfill for next test
      if(n<=MAX_PREFIXES){
	 if(n==1 && str) prefixes[0] = 0;
	 sz = 3 + n;	// PREFIX n <n chrs> 0
	 memmove(dfa + sz, dfa, (mp - dfa));
	 dfa[0] = PREFIX; dfa[1] = n; memcpy(dfa + 2, prefixes, n);
	 dfa[sz - 1] = 0;
	 mp += sz;
      }
   }
   return mp;
}

   /* Find prefixes and suffixes for op that *will* be (but isn't currently)
    * closed:  (dfa[sp or tp->botAddr .. mp]).
    * ie in a*: sp --> CHR a, (a)*: botAddr --> BOT 1 CHR a EOT 1 <-- sp
    * (?:a*b)* botAddr --> [PACMAN] CLO a END b END EOT 99 <-- sp/mp (fake op)
    * with no END <-- doesn't matter as _hooverPrefix() only looks at the
    * first op of "consequence", ie won't see phantom EOT ("()" invalid).
    *
    * Is closure multiple choice or just a consume?
    * Returns: 0 (need to fork), CLO_PACMAN (no fork needed, just consume)
    * 
    * Given A*B, we are looking to see if A & B are disjoint. If they are,
    *   we know the greedest A* is the winner (as A can not match B). The
    *   problem is how to determine A & B. Since we are looking at A*, that
    *   has been compiled so we can look at the DFA (for A). For B, compile
    *   ahead, just far enough to know what we need to know about B.
    * I'm looking at the simplist test of disjointness: the first
    *   "character" of A & B. Eg, (aa) and (ab) are disjoint but I don't see
    *   it.
    * Within a closure, a closure (*,?,{0,}, not +, {n,} is match anything
    *   because of the zero case. In (a+b)+c there will always be a test for
    *   a but not so in (a*b)+c. The former has one choice: consume a's (to
    *   b, == PACMAN), the latter, many: (!*\w)+c match abcd
    * "Normally", the prefix is the "thing" (eg a* --> [a], (abc)* --> [a]).
    *   If looking for a prefix in something that is a closure (eg (a*b)*c
    *   at *2), have to keep looking to find a "non-zero" thing: --> [ab]
    *   stopping at *2: (a*b*)*c has the same prefix.
    */
static int packRat(
   UChar *p, Byte *sp, Tag *tp, Byte *dotFixes,
   CompileState *cscape, char **error)
{
   Byte aset[BITBLK] = { 0 }, *d, *mp = cscape->mp;
   int n, pacman = 0, op = *sp, str = 0, end = 0;

   *error = 0; 
   if(dotFixes) *dotFixes = 0; 
   if(op==ANY) goto suffix;	// check for .*b, .?b, .{}   . has no prefix

   // Since dfa is not zero'd, it is garbage after mp, so put an END to it.
   // Or previous look aheads may have left droppings
   if(*mp==EOT) mp += 2;	// fake EOT (EOT 99)?
   *mp = END;

   if(op==EOT || op==EDON)
	n = _hooverPrefix(tp->botAddr, aset,2,&str,0,0);  // (a)*, (a*b)*c
   else n = _hooverPrefix(sp,	       aset,0,&str,0,0);  //  a*
   if(n){	// found a, now find b
      DEBUGCODE( printf("ASET ["); for(n = 0; n < MAXCHR; n++) if(ISINSET(aset,n)) printf("%c",n); printf("]\n"); )

   suffix: ;
      Byte  bset[BITBLK] = { 0 }, 
           *tagLogSP, tagLog[RE_MAX_TAG];  // likely to be mangled
      Byte *stake;
      int   _,c;
      char *s;
      Str   str, *strSP;
      Tag   tagstk[COSMO_TAGS], *tagstkSP;

      // save copies of data that will be munged
      memcpy(tagLog,cscape->tagLog,RE_MAX_TAG);
         tagLogSP = cscape->tagLog; cscape->tagLog = tagLog;
      memcpy(tagstk,cscape->tagstk,sizeof(tagstk));
         tagstkSP = cscape->tagstk; cscape->tagstk = tagstk;
      memcpy(&str,cscape->str,sizeof(Str));
         strSP    = cscape->str;    cscape->str    = &str;
	 str.sz   = 0;	// we are now out of sync with chr2str(), just reset

//      *(stake = cscape->stake = mp++) = STAKE; cscape->mp = mp;
      stake = cscape->stake = mp; STORE(STAKE); cscape->mp = mp;
      *mp = END;	// in case somebody looks
      // compile ahead so I can find b. Don't compile leading * == a
      s = compile(p + 1,cscape,1);

      // restore data pointers to original
      cscape->tagLog = tagLogSP;
      cscape->tagstk = tagstkSP;
      cscape->str    = strSP;

      if(s){ *error = s; return 0; }

      /* Compile stops at text or, if in tag, compiles the tag (in case
       *   it is a NODE) and repeat.
       * If STAKE is in a NODE, skip to EDON and then look for suffix in
       *   the next thing. If STAKE AORB .. EDON (no opening NODE)
       *   or STAKE .. EDON
       * If STAKE in front of a NODE, look in NODE for suffix: STAKE NODE
       */
      stake++;
      if(*stake!=NODE && (d = dfaScanForward(stake,EDON,1,0)) ){
	 Byte *e;	// (a+|(b+|c)): at b : two dangling EDONs after STAKE
	 for(d++; (e = dfaScanForward(d,EDON,1,0)); d = e + 1) {}
	 stake = d;
      }
      n = _hooverPrefix(stake,bset,3,&_,&end,0);
      if(end) return CLO_PACMAN;	// a*, a*$, .*$, a*b
      if(n){
	 DEBUGCODE( printf("  BSET ["); for(n = 0; n < MAXCHR; n++) if(ISINSET(bset,n)) printf("%c",n); printf("]\n"); )
	 if(op==ANY){	    // .*b, .*[ab] check
	    if(dotFixes){  // we'll use dotFixes[0] for count ala PREFIX
	       for(c = 0, n = 1; c < MAXCHR && n < MAX_PREFIXES; c++)
		  if(ISINSET(bset,c)) dotFixes[n++] = c; // DOTSTARz
	       if(n==MAX_PREFIXES) n = 1;		// too many
	       dotFixes[0] = (Byte)(n - 1);
	    }
	    return 0;	// leave post STAKE code. Or stake[1] = '\0';
	 }

	 for(pacman = CLO_PACMAN, n = 0; n < BITBLK; n++)
	    if(aset[n] & bset[n]){ pacman = 0; break; } // same chr in both
      }
      *stake = END;	// 'cause I don't want to see the tailings
   }
   return pacman;
}

  //////////////////////////////////////////////////////////////////////////
 ////////////////////////// Run the DFA ///////////////////////////////////
//////////////////////////////////////////////////////////////////////////

   /* Ponder:
    * -Multibyte fetch: read n bytes (every time) of dfa as eg an int64,
    *   then break it up as needed. I have my doubts (dfa is small, hot and
    *   is probably in the cache), would have to pad the dfa (back (for
    *   overflow protection) and front to get the alignment right for int).
    */

   // If I were to malloc the Fibers vector, each Fiber would only 
   // have the actual tags actually used (vs RE_MAX_TAG)
typedef struct Fiber{	// a "green" thread
   Byte    *dfa;
   UChar   *lp; 
   char    *bopat[2*RE_MAX_TAG]; // same layout as call to regExpMatch()
   struct Fiber *prev, *next;	// doubly linked list
   #if PAYLOAD
     Byte *payloadA, *payloadB;	//!!! if this goes, make these 16 bit offsets
   #endif
   unsigned gid:32;		// group ID for ?+*
   unsigned serial:32;		// serial number of this fiber
   unsigned id:16;		// id for debug, doesn't expand struct
   unsigned running:1, live:1;
}Fiber;		// 368 bytes 64 bit pointers

   /* The number of Fibers.
    * How many depends mostly on the number of "active" closures (see Russ's
    *   exmaple). While searching can be faster with more, it is not major
    *   (single threaded after all). A bigger issue is Fibers are a big
    *   array so more add up pretty fast.
    * I test 5..20 and use 20. There are reasons not to use less than 5 -
    *   HEADROOM is typically 3 and if NUM_FIBERS is 4 seg fault so I won't
    *   compile those cases.
    */
#define NUM_FIBERS	20  // 20 works for me, !! > HEADROOM + 1

#define DOT_SPANS	15	// the number of .* closures in DFA, soft
#define DFA_SPANS	30	// OR can create a lot of spans
typedef struct{ Byte *dfa; UChar *begin; }		       DotSpan;
typedef struct{ Byte *dfa; UChar *begin, *end; unsigned w, n; }DfaSpan; // fastest
//typedef struct{ Byte *dfa; UChar *begin, *end; unsigned w,n; UChar *wp; }DfaSpan;// for testing

typedef struct{ UChar *begin, *end; unsigned width; }PrefixSpan;

typedef struct{
   Fiber    fibers[NUM_FIBERS];		// Fiber queue
   Fiber   *first, *last, *freeList;	// linked lists of Fibers
   int	    fsz;			// number of live Fibers
   Byte	    notags, hasRefs, biggusMatchus, firstMatch, oie;
   Byte	    errorCode, forked, pacman, nospan, clo1;	// start of re-zero'd
   unsigned serial, winningSerial, fors;
   unsigned gid:32, winningGID:32;	// group ID for ?+*, can roll over
   UChar   *ep;		// global so parent can know if matched happened
   UChar   *bol, *eos;	// begining/end of line/string (static)
   UChar   *mbol;	// where match starts (if RE_SEARCH, >= bol)
   UChar   *are;	// used by CLO/CLOP/ONE/CLOMN --> fork()
   char   **bopat;	// point to the "master" copy (which includes eopat)
   ReErrorInfo *epac;
   PrefixSpan pspan;
   DotSpan    dotSpans[DOT_SPANS];	// because I don't lock step lp
   DfaSpan    dfaSpans[DFA_SPANS];
   int        spans, spnIdx, spans2, spn2Idx;
   STATSCODE( int hw; int forks; )  // track number of Fibers created
   STATSCODE( int hwgid; int hws; ) // max gid & serial
   DEBUGCODE( Fiber *f;)    // current Fiber. Fuzzy as GC recursion reorders
}MotherShip;	// aka Ship of State  8,392 bytes 64 bit pointers & 20 Fibers

typedef struct{    // State for OR/Node morphed into packet of state info
   Byte  *dfa;
   Fiber *f;
   Byte   badDFA, noHolds, theEnd, dup; //edon;
}Stator;

static UChar *pmatch(MotherShip *, Byte *dfa, UChar *lp, 
		     char *bopat[], Stator *);
static int    pullThread(MotherShip *,Fiber *runThisOne);
static int    forkk(
   MotherShip *, Byte *, UChar  *, char **, 
   Stator *, unsigned,unsigned,int);

#if DFA_DEBUG
   static Byte *_dfaaddr0;   // for debug: dfa - _dfaaddr0 --> address in DFA
   #define DFA_ADDR(_,dfa) (dfa - _dfaaddr0)
#endif

#if DFA_STATS
static void updateHW(MotherShip *m){
   if(m->hwgid < m->gid)    m->hwgid = m->gid;
   if(m->hws   < m->serial) m->hws   = m->serial;
}
static void stats(MotherShip *m, char *msg){
   printf("%s: Fibers: %d  Dups/fluf: %d  gids: %d  serial: %d  Dot Spans: %d, Dfa Spans: %d\n",
      m->biggusMatchus ? "BiggusMatchus" : msg,
      m->hw,m->forks - m->hw,m->hwgid,m->hws,m->spans,m->spans2);
}
#endif

/* regExpMatch: Run dfa to find a match, either static or search.
 *
 * Special cases for start of DFA (some of):
 *  END
 *	regExpCompile() failed, poor luser did not check for it. Fail fast.
 *  CHR (RE_SEARCH)
 *	Locate the character without calling pmatch(), and if found, call
 *	  pmatch(). Because memchr/strchr/strstr/memmem are *much* faster
 *	  then pmatch. 
 *	If a match is not found, memchr to next character and repeat. Thus
 *	stepping through text in chunks vs character by character. Unless
 *	"a!" search "aaaaaaaaaaaaaaaa!" then ?slower? than pmatch.
 *  STR (RE_SEARCH)
 *	Similar to CHR but with STRs.
 *	strstr/memmem to start of string in text. If pmatch fails, move to
 *	  (start point)[1] (not end of start as overlaps are a thing),
 *	  repeat.
 *	aa\d search aaa2
 *  DIGIT (RE_SEARCH): "\d", "\d+", "(\d)", "(\d+)", (a|b|c), etc
 *	Similar to CHR but with 10 potential start points and too much
 *	state to maintain.
 *	Build list of start points.
 *	Sort left most first: 
 *	  pmatch(start point), next start point, repeat.
 *	This can be a huge win - 32x for (\d\d\d)\)\s+(\d{3}-\d{4})
 *	  18x for (\d{3}-|\(\d{3}\)\s+)(\d{3}-\d{4})
 *	  searching this file.
 *	Need to investigate multi-character search routines.
 *
 * If a match is found, bopat[0] and eopat[0] are set to the beginning and
 *   the end of the matched fragment, respectively.
 *
 * Input:
 *   dfa:   DFA returned by regExpCompile()
 *   text:  String to match
 *   flags: Bits. See zkRE.h
 *      RE_MID : If text points into the middle of a bigger text,
 *          ie ^ is not text[0]
 *	  If set, text[-1] MUST be at valid! A couple of OPs will look
 *	    there if they are allowed.
 *      RE_SEARCH : Move start forward on each fail trying to find a match.
 *      RE_1ST_MATCH : Stop at first match found. Might not be the longest
 *        match. Faster if match doesn't consume the entire input or
 *        multiple matches.
 *      RE_ALL_TAGS_COSMETIC : Treat () as (?:). This enables some
 *        optimizations.
 *   tags:  char *tags[2 * RE_MAX_TAG] or 0, these are the "(" ptrs into text
 *      if tags[0..RE_MAX_TAG - 1] != 0 then
 *        tags[n]-->start of match, tags[RE_MAX_TAG + n]-->end of match
 *      If tags==0, they are ignored and the match/search can be faster.
 *      tags are zero'd.
 *   ReErrorInfo: Filled in if match failed badly. Can == 0.
 * Returns:
 *   0: Fail, ReErrorInfo may have been set (it was cleared)
 *   1: Match, tags set
 */
int regExpMatch(Byte *dfa, char *text, char *tags[],
		unsigned int flags, ReErrorInfo *epac)
{
   #define REX_FAIL	0
   #define REX_MATCHED	1

   Byte   *afa, *pstr = 0;
   UChar  *lp  = (UChar *)text, *ep = 0, 
          *bol = lp, *eos = lp + strlen((char *)lp);
   char  **bopat, **eopat, *fakeTags[2 * RE_MAX_TAG];
   int	   move   = (flags & RE_SEARCH);
   int	   notags = 0, dfaFlags, zero = 0;
   char   *prefix_lps[MAX_PREFIXES] = { 0 };
   Stator  stator;		// OR state for moving around the DFA
   MotherShip m = { 0 };

   #if !HOME_BREW_CTYPE_H	// also done in regExpCompile()
   if(!wordTableDefined){	// not thread safe
      wordTableDefined = 1;
      for(int n = 0; n <= MAXCHR; n++) if(IS_ALPHA(n)) CHSET(wordTable,n);
   }
   #endif //HOME_BREW_CTYPE_H

   if(epac){
      memset(epac,0,sizeof(ReErrorInfo));
      epac->errorMsg = epac->txt;  // txt == '\0'. So don't printf("%s",null)
   }

   if(!dfa) return REX_FAIL;

   DEBUGCODE( _dfaaddr0 = dfa;  )
   dfaFlags = *dfa++;
   if(dfaFlags & DFAF_PINNED) move = 0;	// leading ^ or .*

   if(*dfa == END) return REX_FAIL;	// munged automaton. Never matches
   if(*dfa==BOL){	// anchored: match from BOL only
      if(flags & RE_MID) return REX_FAIL;	// text[0] not start of line
      dfa++;		// do this check only once
   }

//what should happen if !tags & back refs? GIGO? error?
   if(flags & RE_ALL_TAGS_COSMETIC) notags = 1;	// redundant to !tags
   if(!tags){ tags = fakeTags;      notags = 1; }
   bopat = tags; eopat = EOPAT(bopat);

   // initialize the MotherShip
   m.bopat	= tags;
   m.bol	= bol; m.eos = eos;
   m.notags	= notags;
   m.hasRefs	= dfaFlags & DFAF_HAS_REFS;
   m.firstMatch = flags    & RE_1ST_MATCH;
   m.epac	= epac;

   {	// initialize Fiber lists
      Fiber *f;
      int    n;
      m.freeList = m.fibers; m.first = m.last = 0;
      for(n = 0, f = m.fibers; n++ < NUM_FIBERS; f++)
         { f->id = n; f->next = f + 1; f->live = 0; }
      m.fibers[NUM_FIBERS - 1].next = 0;
   }

tiptop:		// start over, as in doing a search
   // refurb MotherShip for a continued mission
   // mass zero instead of m.a = m.b = m.c ... = 0  35 bytes
   // Don't need to do this everytime, revisit if slower, and it is,
   //   measurable but pretty small (< 0.001s compared to DOTSTARz for 200k)
   STATSCODE( updateHW(&m); )
   memset(&m.errorCode, 0,
	  offsetof(MotherShip,bol) -  offsetof(MotherShip,errorCode));
   // match fail means all Fibers have run and died, ie lists initialized
   DEBUGCODE( if(m.fsz){ printf("Fibers still queued?!?\n"); return REX_FAIL; } );

   memset(bopat,0,2*RE_MAX_TAG*sizeof(char *));	// wipe all tags. Overkill

   afa      = dfa;		// dfa after PREFIX
   bopat[0] = (char *)lp;	// need state for Fibers, prefix matching
   memset(&stator, 0, sizeof(Stator));

   // Restart point after look ahead, a clean match
   // See if I can help things along.
   if(*dfa==PREFIX){  // optimizations for RE_SEARCH
      int   sz       = dfa[1];
      Byte *prefixes = dfa + 2;
      
      afa = dfa + sz + 3;

      if(!move) goto onWithIt;	// !RE_SEARCH == no prefixing, gotta inc afa!
      /* I would like to fork all start points and go but the engine is
       * longest wins which means later start point wins can (and do) win.
       * I don't want to add eagar groups (fork in reverse order). Longest
       * would still hose,
       * So one at a time it is and welcome to the spaghetti factory.
       */
      if(pstr || *prefixes==0){	// STR
	 if(zero==0){
	    pstr = dfaScanForward(afa,STR,1,0);
            zero = 1;
	 }else lp = (UChar *)prefix_lps[0];

	 #if ANDTHENULL	// orginally because Windows does not have memmem
	    lp = (UChar *)strstr((char *)lp, (char *)(pstr + 2));
	 #else
ms->eos
	    lp = memmem(lp,strlen((char *)lp), pstr + 2, pstr[1]);   eos
	 #endif
	 if(!lp) goto fail; //return REX_FAIL;

	 bopat[0]      = (char *)lp;
	 prefix_lps[0] = (char *)(lp + 1);	// STR can overlap

	 if(afa==pstr){		// skip over STR, rather not repeat it
	    int n = afa[1];
	    #if ANDTHENULL
	       lp += n - 1;
	    #else
	       lp += n;
	    #endif
	    afa += n + 2;
	 }
      }else{	// serialize prefix points
	 int   n, c;
	 char *ptr, **qtr;

	 if(zero==0){	// initialize to first start points, once
	    for(n = 0, c = 0; c < sz; c++)	// build sparse vector of start points
	       // memchr would be better? eos - text
	       if( (ptr = strchr((char *)lp, prefixes[c])) )
		  prefix_lps[n++] = ptr;
	    if(!n) goto fail; //return REX_FAIL;
	    zero = n;		// size of sparse array of start points
	 }
	 // find left most start point
	 for(ptr = 0, qtr = prefix_lps, n = 0; n<zero; n++,qtr++)
	    if(*qtr && (!ptr || (*qtr < ptr))){ ptr = *qtr; c = n; }
	 if(ptr){
	    lp		  = (UChar *)ptr;  // left most remaining start point
	    bopat[0]	  = ptr;
	    prefix_lps[c] = strchr(ptr + 1, *ptr); // better: collapse null entries
	 }else goto fail; //return REX_FAIL;

	 // now match at start point
      }
   }

onWithIt:
   DEBUGCODE( if(move) printf("--------------->Starting search @%-.40s\n",lp) );
m.mbol = lp;
   ep = pmatch(&m,afa,lp,bopat,&stator);  // match or queue Fibers

   #if 0 	// or: (and next #if 0 goes away) ever so slightly slower?!?
      forkk(&m,afa,lp,bopat,&stator,0,0, 0);
      pullThread(&m,0); ep = m.ep;
   #endif
   #if 0 // if Fibers *could* be queued, they will be and pmatch() won't match
      if(ep){
	 if(m.forked && (m.sz && !m.biggusMatchus)){  // unresolved business
	    // Might not be *the* match if there are Fibers to run
	    // Unless there is a better match, this one wins
	    m.ep = ep; pullThread(&m); ep = m.ep;
	 }
      }
   #endif

   if(!ep){	// no match or Fibers queued
      if(stator.badDFA || stator.noHolds || m.errorCode){
      fail:
	 STATSCODE( updateHW(&m); stats(&m,"No match"); )
	 return REX_FAIL;
      }

      /* If pmatch() forked:
       *  - ep likely not valid
       *  - If no fibers queued, m.ep is valid
       *  - But, to salt the wound, m.ep may not be "real": a fiber won but
       *    there may be queued fibers that are better winners
       */
      if(m.forked){
	 if(m.fsz && !m.biggusMatchus && (2==pullThread(&m,0)))
	    goto fail;		// something bad happened
	 // if biggusMatchus, there will be live Fibers
	 if( (ep = m.ep) ) goto success;  // ep was 0, Fiber may have matched
      }

      // RE_SEARCH match failed, move to next character and try again
      // or at end of text
      if(move && !m.oie && (zero || (*lp && *++lp))){ // more text to search?
         // if BOL, test at top has turned off move
         //if(*dfa==BOL) return REX_FAIL;  // can't be at BoL anymore
	 #if DO_HOLDS
	 // If we get here all HOLDS have passed so we don't so them agan
	 // The first ops in a DFA: BOL HOLDS or HOLDS, but see comment above
	 // Yeah, but those HOLDS may be behind us and that matters
	 //while(*dfa==HOLDS) dfa += 2;
	 #endif	// DO_HOLDS

	 DEBUGCODE( printf("--------End--------------%d %d\n",m.spans, m.spans2); )
	 goto tiptop;
      }
      goto fail; // return REX_FAIL;
   }// !ep
   // success!

success:
	// set open tags and tags that should have been opened to ""
   if(notags)
      for(int n = RE_MAX_TAG; --n; ) bopat[n] = eopat[n] = 0; // [0] not a tag
   else      
      for(int n = RE_MAX_TAG, z = 0; --n; ){    // bopot[0] not a tag
	 if(!z && bopat[n] && eopat[n]) z = 1; // biggest valid tag
//       z |= (bopat[n] && eopat[n]);	      // biggest valid tag
	 if(bopat[n] && !eopat[n])
	    eopat[n] = bopat[n];	    // set unclosed tag to ""
	 else if(z && !bopat[n])	   // set missed tag to ""
		 bopat[n] = eopat[n] = (char *)ep;
      } 

   eopat[0] = (char *)ep;  // entire matched, bopat[0] set up there pre-match

   STATSCODE( updateHW(&m); stats(&m,"Match"); )
   return REX_MATCHED;
}

    // Not void so caller can "return _regExpFail();"
static UChar *_regExpFail(
   MotherShip *m,char *msg, int errorCode, Stator *stator)
{
   DEBUGCODE( if(m->errorCode){ printf("BOOM\n"); return 0; } )  // not supposed to happen

   stator->badDFA = 1;		// general signal fatal error has occured
   m->errorCode   = errorCode;
   m->ep	  = 0;
   if(m->epac){
      m->epac->errorCode = errorCode;
      m->epac->errorMsg  = msg;
   }

   return 0;		// longjmp() would be nice here
}


/***************************************************************************
 *            Cooperative threads for "back tracking"			   *
 ***************************************************************************/

#if DFA_DEBUG		// debug routines
   // if you want to call these in GDB, put a live refernce somewhere:
   // eg in forkk:  "listFibers;"  or clang will leave it out of the exe
static int inList(MotherShip *m, int id){
   Fiber *f;

   for(f = m->first; f && f->id!=id; f = f->next) ;
   if(!f || f->id!=id) 
      { printf("DID NOT FIND FIBER #%d\n",id); return 0; }
   return 1;
}
static void listSz(MotherShip *m){
   Fiber *f;
   int    szl, szd;

   for(szl = 0, f = m->first;    f; f = f->next, szl++) ;
   for(szd = 0, f = m->freeList; f; f = f->next, szd++) ;
   printf("%d: Live Fibers: %d Dead Fibers: %d\n",szl + szd, szl,szd);
}
static void listFibers(MotherShip *m){
   printf("%d Fibers:\n",m->fsz);
   for(Fiber *f = m->first; f; f = f->next)
      // printf("Fiber #%02d/%d: %s\n",f->id,f->gid,f->lp);
      printf("Fiber #%02d/%d/%d@%2ld%s(%s):%-.40s\n",f->id,f->gid,f->serial,
	 f->dfa - _dfaaddr0, f->running ? "+?" : "",
	 f->running ? "running" : "ready", f->lp);
}
static void listSpans(MotherShip *m){
   DotSpan *ds  = m->dotSpans;
   DfaSpan *dfs = m->dfaSpans;
   UChar   *bol = m->bol;

   printf("%d Dot Span:\n",m->spans);
   for(int n = m->spans; n--; ds++)
      printf("%ld: [%ld,$):%-.20s\n",ds->dfa - _dfaaddr0, 
	     ds->begin - bol, ds->begin);
   printf("%d Dfa Span:\n",m->spans2);
   for(int n = m->spans2; n--; dfs++)
      printf("%ld: [%ld,%ld)(%4d) w=%d:%-.20s\n",dfs->dfa - _dfaaddr0, 
	     dfs->begin - bol, dfs->end - bol, 
	     (int)(dfs->end - dfs->begin),
	     dfs->w,dfs->begin);
}
#endif	// debug routines


//////////////////////////////// Spans

    /* DFA Spans: A dfa:span describes a segment of the search text that has
     * been searched: foreach n in length(span): dfa.match(span + n)
     * That segment is exhausted, any future search will not generate new
     * info, so don't look at it.
     * For optimizationing closures and RE_SEARCH. Really important these
     *   stick around as RE_SEARCH will hit them again and again and ...
     * For .*: end of segment is always $
     * It is important to claim the full span before you fork. Otherwise, GC
     *   can cause a race condition (another Fiber accessing your span). If
     *   you have to do it, you will also have to make span adjustments
     *   after every fork.
     * .* as a choke point: Consider "a.*z" search "abcd", Naively, we would
     *   have start points of "a", "b" .. "d". After "a", spans would then
     *   bail at .* for b,c and d but we can do better. When start point "a"
     *   fails, we *know* no subsequent start point can win so don't bother
     *   checking "b", just fail. Op OIE. And, as always, back refs.
     * Circular array, when full, stays full, newest entry overwrites the
     *   oldest. So can just search from zero.
     * Things that turn off spans:
     *   -Back references: Two closures: first sets tag, second (or third or
     *     fourth, ...) sets span that closes path for winning match. ie
     *     path that would be a winner without a ref is no longer the
     *     winner. There can be many paths that are "winners", the "rules"
     *     tell us how to choose one and back refs change them.
     *     > '([cr]..)*.*!\1' / "catrat !cats"
     *       "catrat !rats" works
     *       DOTSTARb: pass 1: \1="rat", span=" !cats", width=6
     *         CHR "!"\1: c!=r fail
     *         this is the winner without ref
     *       DOTSTARb: pass 2: \1="cat", span="rat !cats", width=3:"rat"
     *         can't find "!", fail
     *         this is the winner but pass1 closed this path
     *       DOTSTARb: pass 3: \1=null,  span="catrat !cats", width=3:"cat"
     *         can't find "!", fail
     *     > '.*([cr]..).*!\1'
     *       "catrat !rats" works but not "catrat !cats"
     *       Pretty much the same as above: The [greedy] rat pass shuts the
     *       door on the cat pass.
     *     > RE_SEARCH: '([cr]..).*!\1' / "catrat !rats"
     *       "catrat !cats" works. Search is an eagar closure so this is the
     *       above in reverse.
     *     > OR:  "(...|)([cr]..).*!\2" / "catrat !cats"
     *       Here, OR serves as the first closure
     *   -Alternations: Disjoint spans are a real problem.
     *    Spans of single character closures (ie .* a*) don't care but wide
     *    closures do.
     *   -PREFIX: A problem for wide closures
     */
#define NEXT_SPAN(n,N) (((n) + 1) % N)

static DotSpan *addDotSpan(MotherShip *m, Byte *dfa, UChar *begin){
   DotSpan *ds = m->dotSpans;

   ds = &m->dotSpans[m->spnIdx]; m->spnIdx = NEXT_SPAN(m->spnIdx,DOT_SPANS);
   if(m->spans != DOT_SPANS) m->spans++;
   ds->dfa   = dfa;
   ds->begin = begin;
   return ds;
}

    // inline speed diff not measurable?
    // probably because the compile inlines it without prompting
static inline DotSpan *spanner(MotherShip *m, Byte *dfa){
   DotSpan *ds = m->dotSpans;
   for(int n = m->spans; n--; ds++) if(ds->dfa == dfa) return ds;
   return 0;
}

   // Helper for DOTSTARb & z
static inline int dotsplat(MotherShip *m, Byte *dfa, UChar *lp, int *n){
   DotSpan *ds;

   if(m->hasRefs) return 2;	// back references!

   ds = spanner(m,dfa);
   if(ds){	// span exists
      if(ds->begin <= lp) return 0;  // new is subset of old, lp<begin
      *n = ds->begin - lp;
      if(lp < ds->begin) ds->begin = lp;   // new left of old

   }else	// create span, happens once per DFA
      addDotSpan(m,dfa,lp);	     // lp to end of text is *mine*
   return 1;
}

   /* Notes:
    *   -"a*" match aaabc: Match stops at b ie "a" doesn't match "b" so set
    *    span end to c (lp + 1)
    *   -"(aaa)*" (fixed width closure): match aaaab: match stops at ab but
    *    can set span end to b
    *    I dare you to measure a speed diff
    * 
    * Returns: 0: in span, done, 1: you have work
    * 
    * A span is [start..end), single char span is (lp,lp + 1), empty: (lp,lp)
    *   An empty span is useful as initializer/place holder
    * !caller: initialize _ds to zero!
    */
static int addDfaSpan(MotherShip *m, Byte *dfa, 
		      DfaSpan **_ds, UChar **_lp, UChar **end, int isOR)
{
   DfaSpan *ds = m->dfaSpans;
   UChar   *lp = *_lp;

   *end = m->eos;

   if(m->hasRefs) return 1;	// back references!

   for(int n = m->spans2; n--; ds++)
      if(ds->dfa==dfa){
	 if(ds->begin <= lp && lp < ds->end){	// in span
	    // search in (begin .. begin + w) is special. See gliderGun
#if 1
//if(ds->w && (ds->n < ds->w && !(lp <= ds->wp + ds->w)))printf("BATF\n");
	    // checking w first is faster than just <
	    // (ds->n) is faster yet but just barely and overhad of 
	    //   reseting n to w - 1 not worth it
	    if(ds->w && ds->n < ds->w){ ds->n++; return 1; }
#else
//if(ds->w && ds->n < ds->w) ds->n++;
//!!! wp should point to end of window, then lp < ds->wp, no match
	    if(ds->w && lp <= ds->wp + ds->w) return 3;
#endif
//if(ds->w &&ds->n >= ds->w)printf("HOHO %d\n",ds->n);
	    return 0;	// subset, all searched
	 }

	 //ds->n = ds->w;	// slower
	 *_ds = ds;
	 if(isOR) continue;	// not in this span, maybe another?

	 if(lp <= ds->begin){	// left of span
	    // common: subsequent closures moon walk: a*b* / aaa
	    // a forks bs greedy: bn sets span, bn-1 is left of span
//int n = lp - ds->begin; if(n < -1) printf("do i care %d\n",n);
	    *end = ds->begin; ds->begin = lp;	// lp left of span
	    ds->n = 0;     //ds->wp = lp;
	 }
	 //else (lp >= ds->end) : next chunk(sub clo) or PREFIX
	 // caller will adjust
	 else if(lp >= ds->end) ds->n = 0;  //{ ds->wp = lp; ds->n = 0; }
	 return 1;
      }
   if(isOR && *_ds) return 1;	// [at least one] span exists for dfa
   ds = &m->dfaSpans[m->spn2Idx]; m->spn2Idx = NEXT_SPAN(m->spn2Idx,DFA_SPANS);
   if(m->spans2 != DFA_SPANS) m->spans2++;
   ds->dfa   = dfa;
   ds->begin = ds->end = lp;
   ds->w     = ds->n   = 0;  //ds->wp = lp;
   *_ds	     = ds;
   return 1;
}

   /* For spans that are part of a OR stream.
    * The problem: Consider "(a|b|c|d)" a,b,c,d composites. Prefix &
    *   closures are monotonic, their start points increase or decrease.
    *   Knowing this, a span can bridge disjoint areas knowing they will not
    *   contain a start point. OR start points are spastic so that
    *   assumption is void, two disjoint spans can be on either side of a
    *   valid third span, preventing the first two spans from merging.
    *   If the OR clauses were scheduled monotonically (by length of match),
    *   this issue would be moot but the compiler doesn't know (closure
    *   length is a run time thing) and, at run time, the scheduler doesn't
    *   know the length until after a span has been searched.
    * _ds is an existing span, begin/end is a potentially disjoint span to be
    * merged with _ds or remain stand alone (ie allocated).
    * begin/end share dfa with _ds
    * Notes:
    *   -See op_CLO for discussion of OR
    *   -Would be nice if the compiler noted that, in "(a*|b*)", those
    *    closures are not OR spans. This implementation seems to suppress
    *    extra spans.
    */
static void mergeSpan(
   MotherShip *m, DfaSpan *_ds, UChar *begin, UChar *end, unsigned w)
{
   Byte    *dfa;
   DfaSpan *ds;

   if(_ds->begin == _ds->end ||   // empty span, use it
	  _ds->begin < m->mbol){  // RE_SEARCH has moved past span, recycle
//!!!??? if reuse, can ds->end be > end?
//if(_ds->begin < m->mbol && end < _ds->end) printf("SQUISH\n");
      _ds->begin = begin; _ds->end = end; _ds->w = w;
      return;
   }

   dfa = _ds->dfa; ds = m->dfaSpans;
   for(int n = m->spans2; n--; ds++)
      if(ds->dfa==dfa && !(end < ds->begin || ds->end < begin)){
	 // new span overlaps existing, merge
	 if(begin < ds->begin)  ds->begin = begin;
	 else if(ds->end < end) ds->end   = end;
	 // else subset, not supposed to happen?
	 return;
      }
   // new span is disjoint from all existing spans, add new
   ds = &m->dfaSpans[m->spn2Idx];
   m->spn2Idx = NEXT_SPAN(m->spn2Idx,DFA_SPANS);
   if(m->spans2 != DFA_SPANS) m->spans2++;
   ds->dfa   = dfa;
   ds->begin = begin; ds->end = end;
   ds->w     = w; ds->n = 0;  //ds->wp = lp;

   return;
}

//////////////////////////////////////


#define HEADROOM	3	// 3 or 4. See GC comment below
#if NUM_FIBERS - HEADROOM < 2	// Tell the compiler to complain
   "Configure NUM_FIBERS > (HEADROOM + 1)";
#endif

   /* Can I prune the search tree? Here, only if there is a winning search.
    * gids (group id) are allocated by closures. Closures are queued greedy
    *   (hightest priorty) first and I assume that the first group "winner"
    *   is the longest winner, ie no eariler, or later, group member will
    *   make it past the winner. Thus, given a winner, all other group
    *   members can be pruned. Further, I assert/hand wave that any eariler
    *   group can also be pruned. (The idea being lower gid == higher
    *   priorty and if they have not won before me, they are not going to.
    *   !!!Questionable given the way GC moves forward). (ORs and back
    *   references mess with that). And bigger gid? well if previous holds,
    *   it is an instance of a later (==bigger) closure winning. I only see
    *   one case of this happening: OR ("(.*a|.*b)c*c" match "__bc__ac").
    * To that end, save the "winningest"/biggest gid and everybody <= is
    *   chopped.
    * pullThread sets winningGID
    * ORs don't work because the spit means divergent paths to a win:
    *   -Closures propagate serial so both gid & serial can be present (not
    *    the issue here)
    *   -Closure can cause OR to queue out of order (GC), A later serial
    *    forks, wins and nukes the lower serial waiting to fork (recursion).
    *   -".*(?:(a.+)|a(b)c)." "aaaaaaaabcd"  --> "b" not "abc"
    * Back references: <throwing up my hands>
    * Pre spans: <= [was] *huge* improvement over == for winning match
    * Post spans: *Much* smaller diffs but ...
    *   - Using the info listed in table at top of TAIL_CALL section. The
    *     diff is a complete search [here], not to first match (ie slower).
    *       RE  flags = 0x00	    |    0   |  g==w  |   g<w  |  g<=w  | x 0
    * (1)  .*a.*b.*c.*d		    | 0.0300 | 0.0280 | 0.0032 | 0.0000 | 400X
    * (2)  .*[a_].*[b_].*[c_].*[d_] | 0.0842 | 0.0837 |	0.0190 | 0.0151 |   5X
    * (3)  a*a*ab		    | 0.0006 | 0.0006 |	0.0001 | 0.0001 |  72x
    * (4)  a*a*bc		    | 0.0060 | 0.0059 |	0.0059 | 0.0059 |  --
    * (5)  .*a.*.*bc		    | 0.0461 | 0.0541 |	0.0070 | 0.0070 |   6x
    * (1,3): A match is found *very* early, very little text is searched
    */
// m-->firstMatch, notags  -->  <=
#define GID_CANT_WIN(m,gid) \
  /*0 //*/ \
  /*((gid) && !m->fors && (gid) <= (m)->winningGID) //*/ \
  ((gid) && (m->fors ? (gid) == (m)->winningGID : (gid) <= (m)->winningGID) ) //*/ \
  /*((gid) && (gid) <= (m)->winningGID) //*/ \
  /*((gid) && (gid) < (m)->winningGID) //*/ \
  /*((gid) && (gid) == (m)->winningGID) //*/ \
  /*(gid && (gid + (m->fors ? HEADROOM : 0)) <= (m)->winningGID) //*/ \
  /*((gid && !m->hasRefs) && (gid) <= (m)->winningGID) //*/ \
  /*((gid && !m->hasRefs) && (gid + HEADROOM) <= (m)->winningGID) //*/ \


/* Would like to extend pruning to OR. But, unlike closures, priorty can
 * only be used to break ties, it doesn't opine on path length
 */


    /* Fork/create a thread to continue matching. For closures & nodes.
     * After calling forkk(), op should fail, the forked Fibers will carry
     * on.
     * Input:
     *   payloadA: 0 (normal), 
     *   NOTADUP (not a dup), SUPERDUPER (doesn't set tags)
     * Returns:
     *   0: All queued and will run later. Carry on.
     *   1: A Fiber found *the* match. Or corrupt DFA (see MotherShip).
     *      You shouldn't fork anymore, match is done.
     *   2: Dead lock. Can't continue, stop what you are doing and bail.
     * TODO:
     *   -If dead lock: malloc() another block of Fibers. The compiler could
     *     tell me how many would be needed (at any one time). Maybe.
     * GCC: fork is built-in function, can't use that name
     */
#define NOTADUP	    1	// this must fork and I *know* it is not a dup
#define SUPERDUPER  2	// this does not set tags so don't check them

static int forkk(
   MotherShip *m, Byte *dfa, UChar  *lp, char *bopat[], 
   Stator *stator, unsigned gid, unsigned serial,
   int dupper)
{
   Fiber *f = 0, *last;
   int    s;

//, move serial propagatation here???? fors:
//if(!serial && stator->f->serial) serial = stator->f->serial;

   DEBUGCODE( listFibers; listSpans; )	// for use in GDB

   STATSCODE( m->forks++; )

//   if(m->biggusMatchus) return 1;	// don't think this happens
//   if(m->errorCode)     return 1;	// doesn't happen
   
    /* Don't fork if gid has matched. This happens when .* matches a lot of
     * text: Fork all available Fibers, one of the greedier paths match, the
     * fork()er will fork() another batch etc until all matches are forked.
     * pullThread() also checks but hopefully this reduces thrashing
     */
     if(GID_CANT_WIN(m,gid))
      { DEBUGCODE( printf("GID %d: %d has already won\n",gid,m->winningGID); ) 
        return 1; }

    /* If dfa & lp is the same as an existing Fiber, this is a duplicate and
     *   can be ignored.
     * Well, knock me over with a feather, this happens quite a bit
     *   and makes (?:a?)^na^n eg n==3 "a?a?a?aaa" fast ie no longer O(2^n)
     * However, as Russ notes, this messes with Refs as (..)*.*\1 forks a
     *    bunch at the same place with different values for \1.
     *    There are cases of same dfa, lp & tags so can still ignore those.
     *    ?? if closure/node doesn't set tag, don't need to check.
     * Hint taken from:
     *   Russ Cox: "Regular Expression Matching: the Virtual Machine Approach"
     *   https://swtch.com/~rsc/regexp/regexp2.html
     * Since GC/pullThread changes f->dfa, I would have thought I'd need to
     *   stash dfa0. Testing says no, for this test, dfa==dfa0.
     *   Further, if a fiber dies, pullThread doesn't update f->dfa, so, if
     *   a fiber dies during first run, dead f->dfa also == dfa0, which
     *   means dead fibers have valid dfa/lps for this test (not that it
     *   happens much).
     * Super unfortunately, if there are multiple closures (eg .*a.*b
     *   searching aaabbbbc, aaa & bbb >10), the current set of Fibers are
     *   only a small fraction of current search space: n x m matrix of
     *   dfa x lp; in lock step, m just falls out and does not need to be
     *   saved leaving a vector of size n).
     *   But, if I cache all closures/text spans (only closures fork large
     *     spans), I have a (<n) x 2 array dfa:(start,end), which is
     *     managable. If no back references (the fiber with the "winning"
     *     tag can be a dup).
     *   For 10,000 a's & b's, n==2 and Fiber count drops from 100,627 to
     *     10,033 and forks 110,666 --> 10,034. (With spans, it is now up to
     *     one fiber for each a & b). Making this change absolutely hammers
     *     forkk() with span dups and crushes performance if span checking
     *     isn't moved to the forker (see op_DOTSTAR[b]).
     *     Changing gid check (== to <=) drops fiber count to 33 (40,000 no
     *     match).
     *   More weirdness: (123).*a.*b.*c.*d\1 match "123aaabbbcccddd123"
     *     should be slug bait slow as no span checking but it is just 3x
     *     slower than no ref as it short circuits with biggusMatchus. But
     *     "123aabbccddd123aabbccdd" (no match) blows a gasket.
     */
   if(dupper != NOTADUP){	// DOTSTAR has already done dup checking
      for(s = 0, f = m->first; f; f = f->next) // Refs only matter for live Fibers
      // if(dfa == f->dfa && lp == f->lp){	// a dup, can we ignore?
	 if(dfa == f->dfa &&		// a dup, can we ignore?
	      (lp == f->lp || (m->ep && m->ep >= lp))){
	     //!!! would really like to only compare tags in play
	    if(  !m->hasRefs || dupper == SUPERDUPER ||
		     !memcmp(bopat,f->bopat,sizeof(char *)*RE_MAX_TAG)){
	       DEBUGCODE( printf("forkk(): DUP of %2d/%d:%d<<%d @%ld:%-.40s\n",f->id,f->gid,gid,m->f ? m->f->id : 0,DFA_ADDR(m,dfa),lp); )
	       stator->dup = 1;	// doNodeGlider() needs to know
	       return 0;
	    }
	    else s = 1;	// tags/refs stop this from being a duplicate
	    break;
	 }

   #if 0
      if(!s && !m->hasRefs){	// look at dead Fibers, Russ eg sees a few
	 for(f = m->freeList; f; f = f->next)
	    if(dfa == f->dfa && lp == f->lp){	// a dup, can we ignore?
	       DEBUGCODE( printf("forkk(): Dup of dead %d @%ld:%-.40s\n",f->id,DFA_ADDR(m,dfa),lp); )
	       stator->dup = 1;	// doNodeGlider() needs to know
	       return 0;
	    }
      }
   #endif
   }

   if(m->fsz == NUM_FIBERS){
      _regExpFail(m,"regExpMatch(): forkk(): Dead lock",RE_ERROR_DEAD_LOCK,stator);
      return 2;
   }

   // Queue Fiber
   f	       = m->freeList;
   m->freeList = f->next; 
   DEBUGCODE( if(f->live) printf("NOT DEAD YET\n"); )

   last = m->last;  // !0 for my purpose, which is GC, here so if it is go boom
   if(m->fsz){	// Queue Fibers: first in is first run
      m->last->next = f;
      f->prev       = m->last;
      f->next       = 0;
      m->last       = f;
   }else{   // empty list
      m->first	    = m->last = f; 
      f->next	    = f->prev = 0;
   }

   m->fsz++;
   m->forked = 1;

   f->dfa  = dfa; f->lp     = lp;
   f->gid  = gid; f->serial = serial;
   f->live = 1;   // running == 0

   memcpy(f->bopat,bopat,2*RE_MAX_TAG*sizeof(char *));

   #if PAYLOAD
   if(payloadA){ f->payloadA = payloadA; f->payloadB = payloadB; }
   #endif

   STATSCODE( m->hw++; )
//   DEBUGCODE( printf("Total fibers: %2d: #%2d-->#%2d/%d/%d @%ld:%-.40s\n",m->fsz,m->f ? m->f->id : 0,f->id,gid,serial,DFA_ADDR(m,dfa),lp); )
   DEBUGCODE( printf("Total fibers: %2d: #",m->fsz); )
   DEBUGCODE( if(m->f)printf("%2d/%d/%d",m->f->id,m->f->gid,m->f->serial); )
   DEBUGCODE( else    printf(" 0"); )
   DEBUGCODE( printf("-->#%2d/%d/%d @%ld:%-.40s\n",f->id,gid,serial,DFA_ADDR(m,dfa),lp); )

      /* GC: run fibers hoping some die
       * This is recursive: pullThread() --> closure --> fork() --> GC
       *   --> pullThread   and dead lock if all Fibers are trying to fork()
       *   forkk references a Fiber (bopat), which limits recursion to
       *   NUM_FIBERS: once all Fibers are running (via GC recursion), you
       *   are stuck.
       * Unfortunately: 
       *   -Need some Fiber queue head room as scratch space during GC
       *   -One strategy is: queue full? pullThread, queue, exit.
       *   -That strategy turns queueing into a stack, reversing call order,
       *     hosing closure priorty as it uses the queue for priorty (gid
       *     pruning, setting spans out of order). (Fibers queued as
       *     recursion backs out).
       *   -Want to run the most greedy closure searches first. A grease the
       *    greedest path tends to keep Fiber count low[ish]. The obvious
       *    counter is Russ's example.
       *   -ORs, on the other hand, seem to be more persistant, pile up and
       *    clog the queue. Here, "recursive descent" is the better
       *    strategy. Some pruning strategies don't work here.
       *   -And, non closures, that is the prefered strategy.
       *   -To get around this (queue reversal) and prevent out of order
       *     closures, *if trying to queue a *later* closure and the queue
       *     hits head room, queue (Fiber fn), then tell pullThread to
       *     -->run the just queued fn<-- Fiber. That Fiber is past the
       *     closure that clogged the queue. It will run until END (and die,
       *     freeing up space) or to the next closure, and, if previous
       *     closures are still parked waiting to finish, we will queue fn+1
       *     which is past fn closure and repeat until run out of head room
       *     (dead lock) or fn+m has clear running room. Closures longer
       *     than the queue just park here running one match at a time.
       *     Uggh, I had hoped for more batch processing, here the queue is
       *     just serializing greed.
       *   -If the last closure fills the queue, the above would be out of
       *     order.
       * If there is no headroom, closures can dead lock:
       *   .*a.*.*bc  match aaaaaaaaaaaaabbbbbbbbbbbc (a's == # Fibers)
       *     head room == 2 (3 closures)
       *   .*a.*b.*c.*d match aabbccdde lots of a's b's ..  head room = 3 (4 closures)
       *   Russ's example: head room drops n by hr
       *   Have to queue past each closure until get to clear water letting
       *     a Fiber can run to completion and die.
       *   Leaving a head room of N == # active closures (three for
       *   .*a.*b.*c) seems to remove the problem 
       *   ?I think head room size is equivalent to "nstate" from Russ's VM.
       */
   if(serial && !gid) goto gc;	// OR --> recursive descent (sorta) for priorty

   if(m->fsz >= (NUM_FIBERS - HEADROOM) ){
      if(!serial && !gid) { f = 0; goto gc; }	// doNodeGlider
      // gid & serial --> treat as closure
      // "(?:a*|b)." / aaaaaaaaaaaaaaaabcd  closure propagating serial
      if(gid < last->gid){	// run highest priorty fiber. Russ eg
	 DEBUGCODE( printf("forkk(%d): GC ?/%d/%d @%ld:%-.40s\n",m->fsz,gid,serial,DFA_ADDR(ms,dfa),lp); )
	 goto gc;
      }
      if(gid == last->gid){  // run highest priorty fiber of this closure
	 // often first or last
	 // assumes running fibers have < gid
	 for(f = m->first; f; f = f->next) if(f->gid == gid) break;
      }
      // else gid > last->gid, run f. It is the biggest gid in queue
      DEBUGCODE( else if(gid > last->gid)  \
		   for(Fiber *g = m->first; g; g = g->next) \
		     if(g->gid >= gid && g!=f) \
			_regExpFail(m,"forkk(): GC: gid conflict",RE_ERROR_ASSERT,stator); \
		)    
      DEBUGCODE( printf("forkk(%d): GC %d/%d/%d @%ld:%-.40s\n",m->fsz,f->id,gid,serial,DFA_ADDR(ms,dfa),lp); )
      DEBUGCODE( if(f->running) _regExpFail(m,"forkk(): GC: f running",RE_ERROR_ASSERT,stator); )

   gc:
      if(1!=pullThread(m,f)){  // run until can't run no more or biggusMatchus
	 // a match was found, don't need no steeking resources
	 // or DFA corruption, in either case, stop what you are doing
	 return 1;	// but check m->errorCode
      }
      if(GID_CANT_WIN(m,gid)) // somewhat noop, pullThread catches, really rare
	 { DEBUGCODE( printf("Post GC /%d@%ld: GID %d has already won\n",gid,DFA_ADDR(m,dfa),m->winningGID); )
	   return 1;
         }

      //if(m->biggusMatchus) return 1;	// doesn't happen
   } // GC

   return 0;
}

static void fiberDead(MotherShip *m, Fiber *f){
   Fiber *next = f->next;
   if(--m->fsz){	      // there were at least two Fibers in list
      if(m->first  == f){    // f is first
	 m->first   = next; // there were two so first has next
	 next->prev = 0;
      }else{		  // f is middle or last
	 Fiber *prev	     = f->prev;
	 prev->next	     = next;
	 if(next) next->prev = prev;  // middle
	 else	  m->last    = prev; //  last
      }
   }else m->first = m->last = 0;	// empty list

   DEBUGCODE( if(f==m->f) m->f = 0; printf("DEAD: %d\n",f->id); )
   f->next     = m->freeList;
   f->live     = f->running = f->gid = 0;
   m->freeList = f;
}

static UChar *doNode(MotherShip *, Byte *, UChar *, char *bopat[], Stator *, int);//!!!!!

    /* Move from single threaded pmatch() (recursive desent / depth first
     *   search) to "parallel" pmatch()s (breadth first search, more NFA
     *   like behavior). Minimal recursion, *no* back tracking.
     *   DFA execution is forward only, a thread does not run an op more
     *   than once (athough other threads can run that same op). Semantics.
     *   If I understand Russ's VM paper correctly, the fibers array is 
     *   ThreadList (clist & nlist) in the Thompson & Pike VMs. Fixed
     *   because I don't want to allocate. The/A big difference is I don't
     *   run in lock step, which leads to variable fiber count (zero to
     *   thousands (Russ case) to hundreds of thousands (.*phone#) to
     *   millions but usually < 5).
     * Each fiber represents a fork in the search path (OR, ?, *, +, {}).
     * I *think* this the point where the DFA moves to NFA and I'm doing the
     *   equivalent a lazy conversion of the NFA to DFA.
     * Using a single thread and back tracking via recursion has some
     *   pathological edge cases. By running each path in parallel, we
     *   assume a match sooner than later. Worst case is still worst case.
     * Run Fibers until there are no Fibers to run (or can run).
     *   pmatch() runs a Fiber to the next fork, END (match) or fail.
     *   As a Fiber runs, Fibers will be added and deleted. pullThread()
     *     will be called recursively to free up Fibers (GC). Which means:
     *       -A dead lock can occur (Fiber needs Fibers to continue but all
     *        Fibers are in use).
     *       -MotherShip can change while a Fiber is being run.
     *       -pmatch() adds/delete Fibers (deletes indirectly via recursive
     *	      calls to pullThread()). ie the Fibers list changes
     *	      during pmatch(). f->next, f->prev can change.
     *   A match (op END) might not end the match, as it may not be the most
     *     greedy / longest (arg!, extra work).
     * A call to pmatch() is a likely recursion event:
     *   pmatch()-->fork()/GC-->pullThread()-->pmatch() <repeat>
     *   although the depth is limited (to NUM_FIBERS) because each
     *   pullThread() stalls one Fiber.
     * Path to dead lock: A Fiber runs to a fork(). The new Fiber runs to a
     *   fork(). No Fibers available. So GC: that Fiber is stalled, run all
     *   the other Fibers in the hopes one or more will exit. One of those
     *   Fibers forks() (before any can exit, if any can). GC & repeat until
     *   all Fibers are stalled. So there can be recursion of depth
     *   ~NUM_FIBERS. Dead lock because the only way to free a Fiber is to
     *   run it to exit and it has to fork() to get there, it can't.
     *   Then the stack has to be unwound.
     * Returns:
     *   0: Match to end of text found. MotherShip->biggusMatchus & ep set.
     *      There are live Fibers.
     *   1: All Fibers that could run have been run.
     *      No Fibers == nothing happened.
     *      One or more matches may have been found but did not consume
     *	       all of text. MotherShip->ep set to end of longest match.
     *      There may be stalled fibers (in recursion). In fact, there may
     *         only be stalled Fibers and couldn't run anything.
     *      MotherShip->fsz: >0: stalled Fibers, ==NUM_FIBERS: dead lock
     *   2: DFA corrupt. _regExpFail() was called, 
     *      MotherShip notified, m.ep == 0
     */
static int pullThread(MotherShip *m, Fiber *runThisOne){
   Fiber  *f, *next;
   UChar  *ep;
   int	   ran = 0;
   Stator  stator;

   //if(m->biggusMatchus) return 0;	// doesn't happen

   f = runThisOne ? runThisOne : m->first;
   for(; m->fsz; ){	    // run until list is empty
      if(m->errorCode) return 2;    // when backing out, error state is lost
      if(f->running) next = f->next;	 // a stalled Fiber, skip ie GC time
      else{			// we can run this Fiber
         if(GID_CANT_WIN(m,f->gid)){ // prune Fibers that can't win from ?+* group
	    DEBUGCODE( printf("PRUNEd #%d/%u(%u)/%d(%d)\n",f->id,f->gid,m->winningGID, f->serial,m->winningSerial); )
	    next = f->next;
	    fiberDead(m,f); 
	    goto nextf;
	 }
	 memset(&stator, 0, sizeof(Stator)); ran = 1; 
	 DEBUGCODE( m->f = f; )
	 // pmatch() can add Fibers, which can hose traversal
	 f->running = 1;
	 stator.f   = f;
	 m->fors    = f->serial;
	 ep         = pmatch(m,f->dfa,f->lp,f->bopat,&stator);
	 f->running = 0;
	 if(m->biggusMatchus) return 0;	// gotta love recursion
	 next = f->next;  // fork() appends to list, ie next may have changed
	 if(ep){	// fiber is succeeding
	    if(stator.theEnd){	// a match was found, our job is done
	       unsigned s;
            #if PAYLOAD
	       if(f->payloadA){
		  if(*ep){  // infinite recursion: (aa|a)* match "a"*10, doesn't prune
		     char *_bopat[2*RE_MAX_TAG];
		     if(m->fsz==NUM_FIBERS) return 1; // infinite recursion
		     memcpy(_bopat,f->bopat,2*RE_MAX_TAG*sizeof(char *));
		     doNode(m,f->payloadA,ep,_bopat,&stator,1);  // this is very bad recursion
		  }
		  f->dfa = f->payloadB; f->payloadA = f->payloadB = 0;
		  f->lp  = ep;
		  goto nextf; 
	       }
	    #endif
	       s = f->serial;
	       DEBUGCODE( printf("---->#%d/%d/%d(%d) WINNER(%s)@%ld:%.40s\n",f->id,f->gid,s,m->winningSerial,(ep > m->ep || (ep==m->ep && s<m->winningSerial)) ? "yes":"no",DFA_ADDR(m,f->dfa),ep); )
		  // might not be *the* winner but maybe a "better" winner
		  // gid often == winningGID, sometimes >, don't see <
		  // want biggest gid (== highest priorty) so can prune the most
		  // See comment attached to GID_CANT_WIN
//	       m->winningGID = (f->gid > m->winningGID) ? f->gid :  m->winningGID;
	       if(f->gid > m->winningGID && !m->hasRefs) m->winningGID = f->gid;
//	       if(f->gid > m->winningGID) m->winningGID = f->gid;
//	       if(f->gid) m->winningGID = f->gid;

	       if(m->notags || m->firstMatch){
		  // don't care where the match is, only if match
		  m->ep		   = ep;
		  m->biggusMatchus = 1;		// really done, stop
		  return 0;
	       }
	       if(ep > m->ep || // longest match wins
	            (ep==m->ep && (s && s < m->winningSerial))){
		  if(s) m->winningSerial = s;   // ORs don't get shortcuts
		  m->ep = ep;
		  memcpy(m->bopat,f->bopat,2*RE_MAX_TAG*sizeof(char *));
		  if(!*ep && !s){	// match can't get longer than that
		     m->biggusMatchus = 1;
		     return 0;
		  }
	       }
	       fiberDead(m,f);
	       // see if another Fiber can find a longer path
	    }else{	// pmatch() yielded, swap out
	       f->lp  = ep;
	       f->dfa = stator.dfa;
	    }
	 }else{			// match fail (ep==0) --> Fiber dies
	    if(m->errorCode)	// assume: total corruption & fail
	       // _regExpFail() sets stator.badDFA & MotherShip
	       // but, if backing out, stator *wasn't* set
	       return 2;
	    fiberDead(m,f);	// remove Fiber from list
	 }
      }
   nextf:
      if(runThisOne) break;
      if(!next){		// hit end of Fiber list, back to start
	 if(!ran) break;	// no Fibers or all Fibers stalled
	 f   = m->first;
	 ran = 0;
      }else f = next;
   }//for
   return 1;  // every Fiber that could run, has run
}

//////////////////////// Code used by tail call and manx pmatch()

    /* Process group that contains [at least one] OR:
     *   "(..|..|..)" --> NODE BOT .. AORB .. AORB .. EOT EDON
     *   "(?:..|..|..)" --> NODE   .. AORB .. AORB .. EDON
     * Input:
     *   DFA: points after NODE: .. OR [..OR..] EDON ..
     *   There is an OR in this node (ignoring sub nodes)
     *   Again, ignoring subnodes, the ORs are linear
     * Returns:
     *   stator->dfa points to the op after EDON
     *   0: Node failed. Upstream node might continue to next OR
     *      All clauses forked(), our work here is done.
     */
    /* Arg! GC can change the run order due to recursion.
     *   Stalling nodes during GC works for this cases but causes deadlock in
     *     others.
     *   Serializing each clause works:
     *     Propagating serial and turning off biggusMatchus if serial works.
     */
    /* Hmm, I find a difference of opinion, which wins:
     *   First clause to match or longest match?
     *   "(dog|dogs)" match "dogs" --> "dogs" or "dog" PCRE?
     *   "(a|ab)(bc|c)" match "abc" --> ("ab","c") or ("a","bc")
     *   PCRE, JavaScript: first
     *   Eighth Edition Unix library: leftmost longest
     *   POSIX: uggh
     *   Me: like *: longest wins, priorty eagar aka leftmost longest
     *     Maybe. In (a.+)|a(b)c && a(b)c|(a.+) match abc, a(b)c always wins
     *     because + forks and dies, moving a(b)c to the front of the queue.
     *   a|b|c: I *would* like to fork b & c and continue with a but if GC
     *     happens before I can continue, b or c can win, pre-empting a (a,
     *     b & c total winners). Through the use of serial (priorty) and a
     *     tweak to the GC scheduler, I can fork a & b and continue with c.
     *     after Fibers have set state.
     */
    /* So: I want <left most>/eagar longest results, this mimics depth first
     * search. Closures do their greedy thing but are contained within their
     * enclosing clause. So, recursive descent it is.
     * -Spans prevent repetitive work.
     * -forkk implements. Otherwise, GC could result in out of order and the
     *  compiler would need to annotate Node so I could pre-allocate bread
     *  crumbs.
     * -The ugly: a clause ties up a Fiber until it dies: Node Node ... will
     *  dead lock.
     * -Closures stop descent and search becomes out of order. So, search
     *  paths are annotated with bread crumbs to sort ties ("eagarer"
     *  winners, tie == same match length) as they won't arrive in order (eg
     *  timed event vs mass start event, ties broken in favor of earlier
     *  starter). (Unsure know how to, given a winner, to determine if
     *  existing, and future, clauses can not win (as I do with closures)).
     * 
     *  Further, in "(?:(a.*)|a(b)c)d", the a* closure is considered part
     *  of, the same as, the first clause - the same bread crumb so sorting
     *  works when as a(b)c finishes first (abcd).
*  I have questions but haven't been able to find the problem RE.
     */
    /* I *assume* (in several places as I can't think of a counter example)
     *   that a clause that consumes the most text will be in the longest
     *   overall path. ie in "(a|b)c", the longest a or b determines the
     *   longest path reguardless of c.
     * If this is true, then (cat|dog) doesn't need to fork and I can
     *   implement (dog|cat)*
     * Recusion (if clause forks eg (a*|b*)) is limited to the number of
     *   Nodes remaining. If that is OK, don't need to fork at all.
     * How to communicate success is an issue: via the MotherShip or
     *   fork(lp,END)
     * Note: (a|b)*c: If I put two dfa pointers (to NODE & c) in Fiber as a
     *   payload, then, if/when the Fiber succeeds (hits BOT END), process
     *   NODE (again), it forks Fibers with payloads, then continue at c. Do
     *   this for all legs of OR. However, this really falls on its face as
     *   it serializes match, I can't detect duplicates and devolves into
     *   recursive descent. Run out of Fibers --> death loop of GC/fork
     *   (aa|a)* match "a"*7 dead locks whereas nodeGlider can do 1000+ fast
     *     (by not doing anthing as it is mostly dups, looks linear).
     *   THIS ONLY works if longest match wins as it is eagar.
     * 
     * Ponder: PACMAN here would mean that all clause prefixes are disjoint
     * and the union is disjoint from the next suffix (eg (a|b+)c), 
     * child closures are PACMAN and non-zero (+, {1,}). If that is the
     * case, which ever clause advances is the winning clause.
     * No forking necessary.
     */
static UChar *doNode(	// dfa[-1] == NODE
   MotherShip *m, Byte *dfa, UChar *lp,
   char       *bopat[], Stator *_stator, int payload)
{
   int      nodeTag;
   int      moreOR = 1; // a Node has at least one OR and I haven't seen it yet
   Byte    *nextOR = dfaScanForward(dfa,AORB,1,0);	// (?:|b), dfa --> |
   Stator   stator;
   unsigned closer = m->fors;	// closer = f->serial ? f->serial : 0;
   #if PAYLOAD
   Byte *plA = (payload ? dfa : 0), *plB = (edon + 2);
   #endif

   #if PAYLOAD
      if(payload==2 && forkk(m,plB,lp,bopat,&stator,0,0, 0,0)) return 0;
   #endif

   DEBUGCODE( printf("doNode: Start at %ld  more OR? %d\n",DFA_ADDR(m,dfa - 1),moreOR); )
   while(1){	// fork() each OR
      DEBUGCODE( printf("doNode: Fork to: %ld: \"%.40s\"\n",DFA_ADDR(m,dfa),lp); )
      if(forkk(m,dfa,lp,bopat,	// *the* match was found, back out
      #if PAYLOAD
	   &stator,0,0,  plA,plB)) return 0;
      #else
	   &stator,0, closer ? closer : ++m->serial, 0)) return 0;
//	   &stator,0, ++m->serial, 0)) return 0;
//	   &stator,0, closer ? closer++ : ++m->serial, 0)) return 0;
      #endif

      // queue [next] OR (if there is another in this node).

      if(!moreOR){	// no more OR, this node has been processed
//!!!??? do I care if no EDON?
	 dfa = dfaScanForward(dfa,EDON,1,0);
	 if(!dfa) break;		// that is bad
	 //_stator->dfa = dfa + 1;	// ??? not looked at
	 return 0; // all branches queued, fake fail to signal run the Fibers
      }

      if(! (dfa = nextOR) ) break;	// there is supposed to be one
      DEBUGCODE( printf("doNode: Try next OR at: %ld more OR? %d\n",DFA_ADDR(m,dfa),dfa[2]); )
      nodeTag = dfa[1];	// clean up if node fails, 0 if "(?:"
      moreOR  = dfa[2];	// hops, >0 means more OR
      dfa    += 3;	// op after OR
      if(moreOR) nextOR = dfaScanForward(dfa,AORB,1,0); // (?:a||c) dfa --> | #2
      // (((a)))(b|c) --> ... NODE BOT 4 b AORB 4 n c EOT 4 EDON
      // clause 1 will set tag 4 (in future), clause 2 won't so I need to
      // (((a)))(?:b|c) --> ... NODE b AORB 0 n c EDON  no tag so don't nothing
      if(nodeTag != 0)
	 bopat[nodeTag] = (char *)lp;  // not if (?: or 0

      if(!moreOR && _stator->f){	// last clause, just continue
	 _stator->f->serial = closer ? closer : ++m->serial;
	 _stator->dfa       = dfa;	// so op_NODE can continue
	 return lp;			// continue from here
      }
   }// while
   return _regExpFail(m,"regExpMatch(): doNode(): bad dfa",RE_ERROR_BAD_DFA,_stator);
}
    /* doNode where pmatch doesn't fork, the compiler says it won't. But we do.
     * For (abc|a.c|a*c)*
     * How is this supposed to work? Soooo many different ways
     *   Record match for all OR clauses
     *   eg: (ab|abc)+  match "abc" --> (0,3) "abc" ambiguous, 
     *           PCRE --> (0,2) "ab" (my longest wins rule)
     *       (ab|abc)+d match "abcd" --> (0,4) "abc", matches PCRE
     *   Need all possible matches
     * Since this is alternation, match order doesn't matter or is left to
     *   right, we can fork as we go.
     * Does *not* handle sub-alternation (nested OR): (a|(b|c)|d)* forks.
     *   It would if nested OP was PACMAN (see doNode()),
     *   I don't think payload would work here.
     * Returns:
     *   >=0 : Count of matches
     *    -1 : error
     */
static int doNodeGlider(
   MotherShip *m, Byte *dfa, UChar *lp, char *bopat[], UChar **eps, int N,
   Byte *efa)
{
   int     nodeTag, n = 0;
   int     moreOR = 1;
   Byte   *nextOR = dfaScanForward(dfa,AORB,1,0);
   UChar  *ep;
   Stator  stator;

   DEBUGCODE( printf("doNodeGlider: Start at %ld  more OR? %d\n",DFA_ADDR(m,dfa),nextOR!=0); )
   while(1){	// fork() each OR
      DEBUGCODE( printf("doNodeGlider: DFA: %ld: \"%.40s\"\n",DFA_ADDR(m,dfa),lp); )
      memset(&stator, 0, sizeof(Stator));
      if( (ep = pmatch(m,dfa,lp,bopat,&stator)) && lp!=ep){
	 if(n==N){
	    _regExpFail(m,"regExpMatch(): doNodeGlider(): cache full",RE_ERROR_OOM,&stator);
	    return 0;
	 }
	 //if(ep!=lp){	// (a||c)*  --> dup but why fork?  Doesn't seem to happen
//!!!serial
	 if(forkk(m,efa,ep,bopat,&stator,0,0, 0)) return 0;
	 if(!stator.dup) eps[n++] = ep;
      //}
      }

      if(!moreOR){	// no more OR, this node has been processed
	 if(!dfa) break;	// ohh, that is bad
	 return n;
      }

      if(! (dfa = nextOR) ) break;	// there is supposed to be one
      DEBUGCODE( printf("doNodeGlider: Try next OR at: %ld more OR? %d\n",DFA_ADDR(m,dfa),dfa[2]); )
      nodeTag = dfa[1];	// clean up if node fails, 0 if "(?:"
      moreOR  = dfa[2];	// hops, >0 means more OR
      dfa    += 3;	// op after OR
      nextOR  = moreOR ? dfaScanForward(dfa,AORB,1,0) : 0;
      if(nodeTag != 0) bopat[nodeTag] = (char *)lp;  // not if (?:
   }// while
   _regExpFail(m,"regExpMatch(): doNodeGlider(): bad dfa",RE_ERROR_BAD_DFA,&stator);
   return -1;
}

    /* A slighty different op_fork() (look at that first), where both lp and
     * # of characters between fork points are unknown (at compile time).
     * PACMAN --> just consume, only one choice, the longest one.
     * Some ickies here:
     *   I *really* do NOT want to recurse: (.)* would recurse strlen().
     *   I *really* do NOT want to cache match points.
     *   But I also really want (a*b)*. So I have strategies: 
     *     1 char width: a* : op_CLO(): Calculation
     *     Fixed width matches: (a.b)*: gliderGun(): Calculation (this code)
     *     Variable width matches: (a*b)*: widerGlider(): Cache
     *     NOTE: fixed/variable width means pmatch(dfa) does *not* fork.
     *       Examples: (abc), (a.c), (a*c)<--pacman   Not: (.*a)
     *   The "normal" CLO & op_fork() assume the matches are one char, here
     *     the chunk size is unknown (at compile time anyway).
     *     Actually, it is <num match ops> characters: (a.b) == 3, (a*b) == ?
     *   Since this is runtime, have to pmatch() to determine the chuck
     *   size, number of chunks and set tags.
     *     (.(.(.)))* 
     *     pmatch() will overwrite tags with the new set.
     *       fork() will copy them. But that is eager.
     *     compile() enforced that pmatch() can't fork() so I know a
     *       call to pmatch() will return match/no match and match length
     *       is constant.
     *   (a*)* is a double pacman: PACMAN CLO tag PACMAN CLO a
     *     which means neither CLOs fork so gliderGun can do the work. Note
     *     that pmatch might both succeed and NOT advance.
     * 
     * Uggh: (a*){2,}[bc] match aaab    PCRE --> [0,4] ""
     * I PACMAN "a" so this fails. Do I care? (a*)*[bc] & (a*)+[bc] work
     * 
     * Uggh, storage and order conflicts. Need to queue Fibers greedy first
     * but can only get there eagar first, which sets tags in reverse order.
     * We know the compiler (for gliderGun) does not allow forks or variable
     * length/width matches in the tag we are closing over which means the
     * number of characters matched is constant. So pmatch() to calculate
     * the width (of each match) and to find the end of the closure. Then
     * back up and fork each closure, capturing tags as needed.
     * 
     * Spans: Unlike DOTSTAR, we are dealing with width W (>1) groups of
     *   characters. W becomes known constant at first pmatch.
     *   The compiler enforces the pattern doesn't fork so something like
     *   "(?:a*b)*" will not repeat (W may be big, which is bad).
     * Fact: Only need to match dfa/lp once, no matter what CLO contains.
     * Prefix spans: If CLO is the first op (eg "(aaa)*", not "b(aaa)*") and
     *   RE_SEARCH, it is special:
     *   -A PREFIX contains the characters that start the span and maybe one
     *    that can not be in the span ("(ab)*c" --> "ac", "([abc]b)*d -->
     *    "abcd"). "." removes: ("(.b)*c" --> "c"). The PREFIX might
     *    effectivily be ".".
     *   -start point will monotonically increase in sporatic steps
     *     DOTSTAR should also but doesn't
     *   -Unlike a "regular" span, this span will *never* be revisited. It
     *    is the only span (for this RE).
     *   -span is <start point, end, width>
     *   -if start is beyond span, span is reset
     *   -if start is in span and:
     *     -any of [start..start + W), it has to be searched
     *       since lp is increasing, just check if in first chunk
     *     -beyond (start + W), it has been searched (have searched all
     *      points modulo W)
     *   -This is huge for "(?:aaaa)*(?:bbbb)*X", W = 4
     *   -Closing a closure: "(?:a*b)*", "(?:a*b*)*" --> no forks --> PACMANs
     *    (compiler enforces) --> span == W --> no matter where in span
     *    match starts, it will end at same point : eagar so start of span
     *    == winner.
     *    Let child spans do the heavy lifting --> (W-1) extra calls to
     *      pmatch/op_CLO (one to find span, the rest fail). Not sure how to
     *      determine this at runtime, would need annotatation to closure to
     *      prune. Right now, the cost is low enough.
     *    If no [child] span, the closures are expensive, it gets really ugly.
     *  -Back references: See commentary in spans code. Not our problem, we
     *    will set all tags, later closures problem to search for them. We
     *    can contain refs but not closures.
     * Generalize:
     *  -If not for back references, prefix spans would not be needed.
     *  -have to account for [begin .. begin + W) aka Ww aka W window
     *  -lp can be: left, in, right of span
     *  -left/right: Both expanding span and reseting span. The Ww
     *   moves to lp.
     *   assert: The only lps that can be in Ww will in the
     *   next (W - 1) calls to gliderGun. There may be less (eg PREFIX past
     *   span, which can miss window reset).
     *  -OR can drop start points into the middle of the span. But, if
     *   outside Ww then I will, or have, looked at that point.
     *   If inside Ww, treat it as above.
     *   ie it just works (to my amazement and skepticism). Unless PACMAN
     *   or GC, which I talked about in op_CLO.
     *  --> So, two options: Time/work vs storage/complexity (minor diffs)
     *    -don't cache lp & count, just let the next W calls through. Can
     *     result in some extra work.
     *    -don't count, use window. More overhead and slower.
     * 
     * (a.c)*d --> CLO BOT 0 10 BOT 1 CHR a ANY CHR c EOT 1 END CHR d
     *			    dfa ^                           efa ^
     * Returns: 
     *   1: You should jump to next op, lp has been updated
     *   0: You are done, branches are forked, fail.
     */
static int gliderGun(MotherShip *ms, Byte *dfa, UChar **_lp, 
     char *_bopat[], Stator *stator, Byte *efa, int tags, int pacman)
{
   char	      *bopat[2*RE_MAX_TAG];
   UChar      *lp    = *_lp, *are = lp, *plp, *ep, *es = ms->eos;
   int	       step  = 0, superduper;
   DfaSpan    *ds    = 0;
   PrefixSpan *pspan = 0;
   unsigned    gid;	// closure group id

   if(ms->clo1){	// grease	??? speed diff if this is in op_CLO?
      pspan = &ms->pspan;
      if(!pspan->begin || lp > pspan->end) pspan->begin = lp; // new/reset span
      else{		// lp is in span
	 if(lp >= pspan->begin + pspan->width) return 0;  
	 // else in [start point .. start point + W) & > previous lp
      }
   }else if(!addDfaSpan(ms,dfa,&ds,&lp,&es,ms->fors)) return 0;
   ms->clo1 = 0;

   memcpy(bopat,_bopat,2*RE_MAX_TAG*sizeof(char *));
   // Consume <a> matches: Compiler says pmatch moves or fails. Unless (a*)*
   while(lp < es && (ep = pmatch(ms,dfa,lp,bopat,stator)) && lp!=ep)
      { plp = lp; lp = ep; if(!step) step = ep - are; }  // step overflow?!?

   if(are==lp) return 1;   // a* match "b": no matches, don't fork, carry on

#if 0
   if(pspan){ pspan->end = lp; pspan->width = step; }
   else if(ds){
      if(ms->fors) mergeSpan(ms,ds,are,lp,step);
      else if(lp > ds->end){ ds->w = step; ds->end = lp; }
   }
#else
   if(pspan){ pspan->width = step; if(*(pspan->end = lp)) pspan->end++; }
   else if(ds){
      if(ms->fors) mergeSpan(ms,ds,are,lp,step);
      else if(lp > ds->end){
	 ds->w = step; 
	 if(*(ds->end = lp)) ds->end++;	// minimal, if any, benefit
      }
   }
#endif

   if(pacman){		// consume, want tags from last [successful] match
      *_lp = lp;	// pacman allows variable width matches
      if(tags){
	 int spam = ms->nospan;
	 ms->nospan = 1;
	 if(*lp) pmatch(ms,dfa,plp,_bopat,stator);
	 else memcpy(_bopat,bopat,2*RE_MAX_TAG*sizeof(char *));  // no matches
	 ms->nospan = spam;
      }
      return 1; 
   }

   superduper = tags ? 0 : SUPERDUPER;	// no tags == don't check tags
   gid = ++ms->gid;	// group this branch so I can prune
   if(step){		// queue matches greedy first
      for(ep = lp; are < ep; ep -= step){  // ep == are + n*step
	 // don't need nospan as fixed width == "a.c" or PACMAN.
	 // PACMAN doesn't get here. In any case, won't call op_CLO to set tags
	 if(tags) pmatch(ms,dfa,ep - step,bopat,stator);  // set tags
	 if(forkk(ms,efa,ep,bopat,stator,gid,ms->fors, superduper)) return 0;
      }   
   }
   // the zero match case: queue args we were called with
   // this case has not set tags
   forkk(ms,efa,are,_bopat,stator,gid,ms->fors, superduper);
   return 0;
}
static int gliderGunN(MotherShip *ms, Byte *dfa, UChar **_lp, 
     char *_bopat[], Stator *stator,  Byte *efa, int N, int tags, int pacman)
{
   if(N){
      char    *bopat[2*RE_MAX_TAG];
      UChar   *lp = *_lp, *are  = lp, *ep;
      int      step = 0, superduper;
      unsigned gid;

      memcpy(bopat,_bopat,2*RE_MAX_TAG*sizeof(char *));
      while(*lp && N-- && (ep = pmatch(ms,dfa,lp,bopat,stator)) && lp!=ep)
         { step = ep - lp; lp = ep; }
      if(are==lp) return 1;
      if(pacman){
	 *_lp = lp; 
	 if(tags){
	    int spam = ms->nospan;
	    ms->nospan = 1;	// it matters. explain why  "(a*)?b*"/"aab"
	    if(*lp) pmatch(ms,dfa,lp - step,_bopat,stator);
	    else memcpy(_bopat,bopat,2*RE_MAX_TAG*sizeof(char *));
	    ms->nospan = spam;
	 }
	 return 1; 
      }

      superduper = tags ? 0 : SUPERDUPER;	// no tags == don't check tags
      gid = ++ms->gid;	 // group this branch so I can prune
      if(step){		// queue matches greedy first
	 for(ep = lp; are < ep; ep -= step){
	    if(tags) pmatch(ms,dfa,ep - step,bopat,stator);
	    if(forkk(ms,efa,ep,bopat,stator,gid,ms->fors, superduper)) return 0;
	 }   
      }
      forkk(ms,efa,are,_bopat,stator,gid,ms->fors, superduper);
   }
   return 0;
}
   // gliderGun but caching matches so I can handle variable width matches
   // I *hate* to duplicate so much code but what to do?
   // !DO NOT call if pacman! That case == gliderGun
static int widerGlider(MotherShip *ms, Byte *dfa, UChar **_lp, 
     char *_bopat[], Stator *stator,   Byte *efa, int tags)
{
   char    *bopat[2*RE_MAX_TAG];
   UChar   *lp = *_lp, *are = lp, *ep, *plp = 0, *cache[500];
   int      n = 0, superduper;
//   PrefixSpan *pspan = 0;
   unsigned gid;	// closure group id

#if 0	// small cache --> won't see huge trees
   if(ms->clo1){
      pspan = &ms->pspan;
      if(!pspan->begin || lp > pspan->end) pspan->begin = lp; // new/reset span
      else{		// lp is in span
	 if(lp >= pspan->begin + pspan->width) return 0;  
	 // else in [start point .. start point + W) & > previous lp
      }
   }
   ms->clo1 = 0;
#endif
   //!!! figure out general spans  ? same, w==width of first match

   cache[n++] = are;
   memcpy(bopat,_bopat,2*RE_MAX_TAG*sizeof(char *));
   while(*lp && (ep = pmatch(ms,dfa,lp,bopat,stator)) && lp!=ep){
      if(plp){ // last cache slot is lp, don't need to cache it
	 if(n==sizeof(cache)/sizeof(UChar *)){
	    _regExpFail(ms,"regExpMatch(): widerGlider(): cache full",RE_ERROR_OOM,stator);
	    return 0;
	 }
	 cache[n++] = lp;
      }
      plp = lp;
      lp  = ep;
   }
   if(are==lp) return 1;

   superduper = tags ? 0 : SUPERDUPER;	// no tags == don't check tags
   gid = ++ms->gid;	// group this branch so I can prune
   if(plp){		// queue matches greedy first
      for(ep = lp; n--; ep = cache[n]){
ms->nospan = 1;
	 if(tags) pmatch(ms,dfa,cache[n],bopat,stator);  // set tags
ms->nospan = 0;
	 if(forkk(ms,efa,ep,bopat,stator,gid,0, superduper)) return 0;
      }   
   }
   forkk(ms,efa,are,_bopat,stator,gid,0, superduper);
   return 0;
}
   // !DO NOT call if pacman! That case == gliderGunN
static int widerGliderN(MotherShip *ms, Byte *dfa, UChar **_lp, 
     char *_bopat[], Stator *stator,    Byte *efa, int N, int tags)
{
   if(N){
      char    *bopat[2*RE_MAX_TAG];
      UChar   *lp = *_lp, *are  = lp, *ep, *plp = 0, *cache[500];
      int      n = 0, superduper;
      unsigned gid;

      cache[n++] = are;
      memcpy(bopat,_bopat,2*RE_MAX_TAG*sizeof(char *));
      while(*lp && N-- && (ep = pmatch(ms,dfa,lp,bopat,stator))  && lp!=ep){
	 if(plp){	// last cache slot is lp, don't need to cache it
	    if(n==sizeof(cache)/sizeof(UChar *)){
	       _regExpFail(ms,"regExpMatch(): widerGliderN(): cache full",RE_ERROR_OOM,stator);
	       return 0;
	    }
	    cache[n++] = lp;
	 }
	 plp = lp;
	 lp  = ep;
      }
      if(are==lp) return 1;

      superduper = tags ? 0 : SUPERDUPER;	// no tags == don't check tags
      gid = ++ms->gid;	// group this branch so I can prune
      if(plp){		// queue matches greedy first
	 for(ep = lp; n--; ep = cache[n]){
ms->nospan = 1;
	    if(tags) pmatch(ms,dfa,cache[n],bopat,stator);  // set tags
ms->nospan = 0;
	    if(forkk(ms,efa,ep,bopat,stator,gid,0, superduper)) return 0;
	 }   
      }
      forkk(ms,efa,are,_bopat,stator,gid,0, superduper);
   }
   return 0;
}

    /* gliderGun/widerGlider for Node (alternation) closures.
     * Gotta keep state: a minimum of two rows of the search tree: (a|b)* has
     *   [up to] two children, each of those two can have two ...
     * Since this is alternation, match priorty is longest or left most so
     *   we can fork as we go, greatly reducing the amount of state we need
     *   save. This does conflict with PCRE.
??????left most-> conflicts with * == greedy?
     * We need to track where an alternation search ends because that is
     *   where the child search starts.
     * 
     * Does not handle nested NODEs: (a|(b+|c))+
     * 
     * Pacman means only the greedest match need proceed, previous matches
     *   can not result in longer matches. There can only be one: if ANY
     *   (a|b)+ fiber stops at c, they will all have the same match match:
     *   the past has no effect on future match. ie no need to fork
     *   Well, ignornig tags, refs and duplicates on the way to the end.
     * Given the duplicate elimination and ref checking forkk does, I'm
     * having a hard time getting motivated to write the code (a proto
     * works). And tag syncing (would have to add another row so I can
     * re-gen the correct tags). And I *have* to remove dups (see next
     * comment) which means digging into MotherShip.
     * 
     * Russ's nasty case revisited: (aa|a)* match "a"*N  == (a?)* 
     *   (--> PACMAN so it is fast. Dup elimination makes it fast even if
     *   not PACMAN (!PACMAN is a bit faster). I don't handle (a?)*a, it
     *   forks).
     * Solution is the same: don't fork duplicates (which forkk handles).
     * And don't cache them all (doNodeGlider()). Caching two rows, after
     *   prune, forks 2*(N+1) times and cache a max of 6. Lucky for me the
     *   Fibers die quickely but caching the tree isn't going to work (ie no
     *   greedy behavior (as done above), gotta be eagar which means longest
     *   wins.
     * Nasties:
     *   (a|b)*(a|b)*X: "a"*n + "b"*n n=5000    RE_SEARCH slow @ 200
     *   n:=11; re:=n.pump(List,'+(1),'*.fp("a")).concat("|") : "(%s)*".fmt(_);
     *   var r=RegExp(re)		--> (a|aa|aaa|aaaa|aaaaa)*
     *   r.search("a")*100) --> doNodeGlider(): cache full  (cache[200/500])
     *   n==17 --> (a)*: a too long
     */
static int nodeGlider(MotherShip *ms, Byte *dfa, UChar **_lp, 
     char *_bopat[], Stator *stator,  Byte *efa, int clop, int pacman)
{
   char  *bopat[2*RE_MAX_TAG];
   UChar *lp = *_lp, *are = lp;
   UChar *cache[500];
   int    n = 0, csz = sizeof(cache)/sizeof(UChar *);

   if(!*lp) return 1;	// a* match "" matches

   dfa += 1;	// skip over NODE

   memcpy(bopat,_bopat,2*RE_MAX_TAG*sizeof(char *));  //??? everytime??

   // build first level of searchtree
   if(-1 == (n = doNodeGlider(ms,dfa,lp,bopat,cache,csz, efa)) )
      return 0;
   if(clop && !n) return 0;	// first round is required

   while(n){   // Build rolling window of two adjacent rows of the search tree
      UChar  **cpp;
      int  s,kk,lsz = n;
      
      for(kk = n, cpp = cache; kk--; cpp++){
	 if(*cpp){
	    // build next level of search trees <<-- tree branches at each OR
	    s = doNodeGlider(ms,dfa,*cpp,bopat,&cache[n],csz - n, efa);
	    if(s == -1) return 0; // error, I assume won't happen after above call
	    n += s;	// start of sibling level
	 }
      }
      // remove previous level
      memmove(cache,&cache[lsz],(n - lsz)*sizeof(UChar *));  // is move zero fast?
      n -= lsz;
   }

   if(!clop) forkk(ms,efa,are,_bopat,stator,0,0, 0); // fork the no match case
   return 0;
}
#if 0
// not usable: does not prune, does greedy "correctly"
static int nodeGlider(MotherShip *ms, Byte *dfa, UChar **_lp, 
     char *_bopat[], Stator *stator,  Byte *efa, int clop, int tags)
{
   char    *bopat[2*RE_MAX_TAG];
   UChar   *lp = *_lp, *are = lp;
   NG	    cache[200];
   int      n = 0, s, tagi = 0, csz = sizeof(cache)/sizeof(NG);
   unsigned gid;	// closure group id

   dfa += 1;	// skip over NODE

   if(tags && *dfa==BOT) tagi = dfa[1];	//!!! maybe misses nested tags? tags iffy
   memcpy(bopat,_bopat,2*RE_MAX_TAG*sizeof(char *));  //??? everytime??

   // build the *entire* tree of start points for efa
   if(-1 == (n = doNodeGlider(ms,dfa,lp,bopat,cache,csz)) ) return 0;
   if(clop && !n) return 0;	// first round is required
   for(int one = 0, two = n; one < two; one = two, two = n)
      for(int k = one; k < two; k++){
	 NG *ptr = &cache[k];
	 s = doNodeGlider(ms,dfa,ptr->eopat,bopat,&cache[n],csz - n);
	 if(s == -1) return 0;
	 n += s;
      }

   gid = ++ms->gid;	// (a..|a.)+ match abc --> "ab" (gid) or "abc" (0)
   for(NG *cp = &cache[n - 1]; n--; cp--){
      if(tags){
	 bopat[tagi] = (char *)cp->bopat;
      	 pmatch(ms,cp->dfa,cp->bopat,bopat,stator);  // set tags
      }
      if(forkk(ms,efa,cp->eopat,bopat,stator,gid,0, 0)) return 0;
   }   
   forkk(ms,efa,are,_bopat,stator,gid,0, 0);
   return 0;
}
#endif

////////////////////////////////////////////

    // Does this compiler support tail calls?
   // We'll use it to "thread" the code, ie goto addr of the op code
#if __clang__ && __clang_major__ >= 16		// v16 and later
   #define TAIL_CALL(f,args) [[clang::musttail]] return (f)(args);

#elif __GNUC__ && __GNUC__ >= 15		// v15 and later
   #define TAIL_CALL(f,args) [[gnu::musttail]]   return (f)(args);
//   my GCC (v13) does not like musttail: "warning: musttail attribute ignored"

#elif _MSC_VER		// MS Visual C
// Requires /O2 or /O2 /GL optimization
// Syntax error I don't understand (missing ";"). Maybe requirements not met?
// #define TAIL_CALL(f,args) [[msvc::musttail]]   return (f)(args);
// #define TAIL_CALL(f,args) __declspec(musttail) return (f)(args);
#endif


/* pmatch: internal routine for the hard part
 *
 * This code is mostly snarfed from an early grep written by David Conroy.
 *   The backref and tag stuff, and various other mods are by oZ.
 *   AORB, STR, HOLDS, CLOP, CLOMN, the tail call version, forkk, back
 *   tracking and general re-formating by C. Durland.
 *
 * special cases: (dfa[n], dfa[n+1])
 *  CLO ANY
 *    We KNOW ".*" will match ANYTHING upto the end of line.  Thus, go to
 *    the end of line straight, without calling pmatch() recursively.  As in
 *    the other closure cases, the remaining pattern must be matched by
 *    moving backwards on the string recursively, to find a match for xy (x
 *    is ".*" and y is the remaining pattern) where the match satisfies the
 *    LONGEST match for x followed by a match for y.
 *  CLO CHR
 *    Scan forward matching the single char without recursion, and at the
 *    point of failure, we execute the remaining dfa recursively, as
 *    described above.
 *  No longer recursive, fork a Fiber to hanle each branch.
 *    Longest x is preferred but is trumped by a longer total match. The
 *    preference is set by forking the longest x before the short x's, thus
 *    the longest x will finish before shorter ones and win in event of a
 *    tie: "(.+)(.+)" match("abcd"). See op_fork().
 *
 * Input:
 * Returns:
 *   0: No match. Check MS->errorCode if it matters
 *      Xstator->dfa: op after the op that failed
 *      Xstator->lp:  char after failed char
 *      if HOLDS failed stator->noHolds==1
 *      _regExpFail may have been called: MS->errorCode != 0
 *   else:
 *      Pointer to end of match
 *      stator->dfa: op after the op that succeeded
 *      At the end of a successful match, bopat[0] and eopat[0] are set to
 *	the beginning and end of the total text matched. bopat[n] and
 *	eopat[n] are set to the beginning and end of subpatterns matched
 *	by tagged expressions (n = 1 to RE_MAX_TAG).
 * Note: Returned value is *only* valid if no calls to forkk() (the compiler
 *   knows). A call to forkk creates seperate processes, disjoint from this
 *   pmatch and they don't talk [to each other]. The MotherShip knows.
 *   If a forker can continue (maybe doNode), there can be both a winner
 *   (m->ep) and a better winner queued.
 */

#ifndef TAIL_CALL	// the big switch or gotos?  This the switch code
 	// If you are looking for comments, read the tail call code

static UChar *pmatch(MotherShip *ms,
   Byte *dfa, UChar *lp,
   char *bopat[], Stator *stator)
{
  UChar
    *e,			// extra pointer for CLO
    *bp, *ep;		// beginning and ending of subpat
  UChar  *are;		// to save the line ptr
  int     op, c, n, z;

  while( (op = *dfa++) != END)		// END==0 
    switch(op){
      case CHR:	 if(!CEQ( *dfa++,*lp++)) goto fail; break;	// op_CHR
      case CHRi: if(!CEQi(*dfa++,*lp++)) goto fail; break;	// op_CHRi
      case STR:							// op_STR
	 n = *dfa++;
	 #if ANDTHENULL
//!!!memcmp
	    z = strncmp((char *)dfa, (char *)lp, n - 1);   // strncasecmp(3), _strnicmp(win)
	    lp += n - 1;
	 #else
            z = memcmp(dfa,lp,n);
	    lp += n;
	 #endif // ANDTHENULL
	 dfa += n; 
	 if(z) goto fail;
	 break;
      case ANY: if(*lp++ == '\0') goto fail; break;	// op_ANY
      case SET:						// op_SET
	 c = *lp++;
	 z = !ISINSET(dfa,c);	// ISINSET(dfa,0) is 0 since can't CHSET(0)
	 dfa += BITBLK;
	 if(z) goto fail;
	 break;
      case NSET:					// op_NSET
	 z = ( (c = *lp++) == '\0' || ISINSET(dfa,c) );
	 dfa += BITBLK;
	 if(z) goto fail;
	 break;
      case BOT:		// op_BOT, OR can reopen tags, slam the door
	 n = *dfa++; bopat[n] = (char *)lp; EOPAT(bopat)[n] = 0; break;
      case EOT:	EOPAT(bopat)[*dfa++] = (char *)lp;		 break; // op_EOT
      case REF:			// op_REF, REF 1-9
	 n = *dfa++; bp = (UChar *)bopat[n]; ep = (UChar *)EOPAT(bopat)[n];
	 if(!bp || !ep) goto fail;
	 while(bp < ep) if(*bp++ != *lp++) goto fail; // I use memcmp in op_REF
	 break;
      case EOL:		// EOL END or EOL AORB ..  if not in tag/node
	 if(*lp != '\0') goto fail;
	 break;		// next op: END or AORB
      case BOL:     if(lp!=ms->bol) goto fail;		  	  break;
      case DIGIT:   if(!*lp || !isdigit(*lp++)) goto fail;	  break;
      case N_DIGIT: if(!*lp ||  isdigit(*lp++)) goto fail;	  break;
      case SPACE:   if(!*lp || !isspace(*lp++)) goto fail;	  break;
      case N_SPACE: if(!*lp ||  isspace(*lp++)) goto fail;	  break;
      case ALPHA:   if(!*lp || !IS_WORD(*lp))   goto fail; lp++; break;
      case N_ALPHA: if(!*lp ||  IS_WORD(*lp))   goto fail; lp++; break;
      case BOW:			// op_BOW
	 if(!(lp != ms->bol && IS_WORD(lp[-1])) && IS_WORD(*lp)) break;
	 goto fail;
      case EOW:		// op_EOW, 'w\0' is OK here
	 if((lp != ms->bol && IS_WORD(lp[-1])) && !IS_WORD(*lp)) break;
	 goto fail;
      case AORB:	 // op_AORB, <tag count><hops to sibling OR>
	 DEBUGCODE( printf("OR1: %ld: tags(%d) Hops(%d)\n",DFA_ADDR(ms,dfa) - 1,*dfa,dfa[1]); )
	 if(*dfa)	// 0 is a flag/place holder, tag 0 is set upstairs
	    EOPAT(bopat)[*dfa] = (char *)lp;	// close my tag: EOT n
	 if(!(dfa = dfaScanForward(dfa + 2,EDON,1,0)))
	       return _regExpFail(ms,"regExpMatch: AORB: No EDON.",RE_ERROR_BAD_DFA,stator);
	 DEBUGCODE( printf("OR2: jumped to %ld\n",DFA_ADDR(ms,dfa)); )
         break;	// --> EDON
      case NODE:			// op_NODE
	 lp  = doNode(ms,dfa,lp,bopat,stator,0);
	 dfa = stator->dfa;
	 if(lp) break;
	 goto fail;
      case EDON: break;			// op_EDON

      case CLOP: z = 1; goto clo;
      case CLO:  z = 0;
      clo:				// op_CLO
      {
	 DfaSpan *ds = 0;
	 UChar   *es = ms->eos;
	 int      f, pacman = ms->pacman;	ms->pacman = 0;

	 if(!ms->nospan && *dfa != BOT)
	    if(!addDfaSpan(ms,dfa,&ds,&lp,&es,ms->fors)) goto fail;
	 are = lp;
	 n   = ANYSKIP;
	 switch(*dfa){
            case ANY:     lp = ms->eos;				       break;
	    case DIGIT:   while(lp < es &&  isdigit(*lp))	 lp++; break;
	    case N_DIGIT: while(lp < es && !isdigit(*lp) && *lp) lp++; break;
	    case SPACE:   while(lp < es &&  isspace(*lp))	 lp++; break;
	    case N_SPACE: while(lp < es && !isspace(*lp) && *lp) lp++; break;
	    case ALPHA:   while(lp < es &&  IS_WORD(*lp))	 lp++; break;
	    case N_ALPHA: while(lp < es && !IS_WORD(*lp) && *lp) lp++; break;
	    case CHR:
	       c = dfa[1]; n = CHRSKIP;
	       while(lp < es && CEQ(c,*lp)) lp++;
	       break;
	    case CHRi:
	       c = dfa[1]; n = CHRSKIP;
	       while(lp < es && CEQi(c,*lp)) lp++;
	       break;
	    case SET: case NSET:
	       while(lp < es && (e = pmatch(ms,dfa,lp,bopat,stator))) lp = e;
	       n = SETSKIP;
	       break;
	    case BOT:
	       f    = dfa[1];
	       n    = dfa[2];
	       dfa += 3;
	       pacman = (f & CLO_PACMAN);

	       if(*dfa==NODE){
		  if(lp && nodeGlider(ms,dfa,&lp,bopat,stator, dfa + n, z, pacman))
		     { dfa += n; goto cloNextOp; }
	       }else{
		  if(z) lp = pmatch(ms,dfa,lp,bopat,stator); // a+ == aa*
		  if(f & CLO_ONE) ms->clo1 = 1;
		  c =  (f & CLO_VWIDTH);
		  f = ((f & CLO_TAGS) && !ms->notags);
		  if(lp && (c ? widerGlider(ms,dfa,&lp,bopat,stator, dfa + n,f)
			      : gliderGun(  ms,dfa,&lp,bopat,stator, dfa + n,f,pacman) ))
		    { dfa += n; goto cloNextOp; }
	       }
	       goto fail;	// are branches queued, our job is done
	       break;
	    default:
	       return _regExpFail(ms,"regExpMatch: closure: bad dfa.",RE_ERROR_BAD_DFA,stator);
	 }
	 dfa += n;
	 if(z==1){	// CLOP: zero matches --> fail else skip that case
	    if(are==lp) goto fail;
	    are++; 
	 }
	 if(ds){
	    if(ms->fors){ if(are != lp) mergeSpan(ms,ds,are,lp,0); }
	    else if(lp > ds->end) ds->end = lp;
	 }

	 if(pacman) break;

      fork:		// op_fork
         {
	    if(are==lp) break;	// only one, don't need to fork
	    n = ++ms->gid;
	    z = ms->fors;	    
	    for(; are <= lp; lp--)  // greedy: longest match goes first
	       if(forkk(ms,dfa,lp,bopat,stator,n,z, SUPERDUPER)) break;
	    goto fail;	// are branches queued, our job is done
	 }
      cloNextOp:
	 break;
      }
      case ONE:   z = 1; goto clomn;
      case CLOMN: z = 0;		// op_CLOMN
      clomn:
      {
	 UChar *tp;
	 int   M,N, star = 0, i, op, Z, flags;
	 Byte  *efa;
	 int    pacman = ms->pacman; ms->pacman = 0;

	 n = ANYSKIP;

	 if(z){ M = 0;      N = 1;      op = dfa[0]; c = dfa[1]; }
	 else { M = dfa[0]; N = dfa[1]; op = dfa[2]; c = dfa[3]; dfa += 2;
		if(N==0){ star = 1; N = M; }
	      }
	 Z = N;
	 if(op==BOT){
	    flags = dfa[1];
	    n     = dfa[2];
	    dfa  += 3;
	    efa   = dfa; // because I increment dfa below
	    Z     = M;	 // then let gliderGun do the rest
	 }
	 for(are = tp = lp, i = 0; i < Z && *lp; i++){
	    switch(op){
	       case ANY:			lp++; break;
	       case DIGIT:   if( isdigit(*lp))	lp++; break;
	       case N_DIGIT: if(!isdigit(*lp))	lp++; break;
	       case SPACE:   if( isspace(*lp))	lp++; break;
	       case N_SPACE: if(!isspace(*lp))	lp++; break;
	       case ALPHA:   if( IS_WORD(*lp))	lp++; break;
	       case N_ALPHA: if(!IS_WORD(*lp))	lp++; break;
	       case CHR:
		  if(CEQ(c,*lp)) lp++;
		  n = CHRSKIP;
		  break;
	       case CHRi:
		  if(CEQi(c,*lp)) lp++;
		  n = CHRSKIP;
		  break;
	       case SET: 	// repeat SET bittab END
		  if( (ep = pmatch(ms,dfa,lp,bopat,stator))) lp = ep;
		  n = SETSKIP;
		  break;
	       case NSET:
		  if( (ep = pmatch(ms,dfa,lp,bopat,stator))) lp = ep;
		  n = SETSKIP;
		  break;
	       case BOT:
		  if( (ep = pmatch(ms,dfa,lp,bopat,stator)) ) lp = ep;
		  break;
	       default:
		  return _regExpFail(ms,
		     "regExpMatch: closure: bad dfa.",RE_ERROR_BAD_DFA,stator);
	    }//switch
	    if(tp!=lp) tp  = lp;   // successful match
	    else	      break;	 // match fail
	    if(i<M)    are = lp; // first M matches are required, next are optional
	 }//for
	 if(i < M) goto fail;	// < min matches
	 if(i==0 && n==ANYSKIP) // then switch maybe not done, skip size unknown
	    n = (dfaScanForward(dfa,END,0,0) - dfa + 1);

	 if(i==M && !*lp){ dfa += n; break; } // {m,n}: only m matches

	 if(star && op!=BOT){	// a{2,}, N=2 --> aaa* == aa+
	    ms->pacman = pacman;
	    goto clo;	// fork a*, dfa --> CHR a, have consumed N "a"s
	 }

	 dfa += n;	// next op

	 if(M==N && !star) break;	// {n} and have matched n

	 if(op==BOT){
	    int wide = (flags & CLO_VWIDTH);
	    c	     = (flags & CLO_TAGS) && !ms->notags;
	    pacman   = (flags & CLO_PACMAN);
	    lp = are;		// in case of PACMAN
	    if(star) i = wide ? widerGlider( ms,efa,&lp,bopat,stator,dfa,    c)     :
				gliderGun(   ms,efa,&lp,bopat,stator,dfa,    c,pacman);
	    else     i = wide ? widerGliderN(ms,efa,&lp,bopat,stator,dfa,N-M,c) :
				gliderGunN(  ms,efa,&lp,bopat,stator,dfa,N-M,c,pacman);
	    if(i) break;
	    goto fail;	// are branches queued, our job is done
	 }

	 if(pacman) break;
	 goto fork;
      }
        break;
      case PACMAN: ms->pacman = 1; break;		// op_PACMAN
      case HOLDS:	// op_HOLDS: HOLDS hops-to-STR (base 1 in this Node)
      #if DO_HOLDS
	 for(n = *dfa, bp = dfa + 1; (bp = dfaScanForward(bp,STR,1,0)) && --n;
	     bp += (bp[1] + 2) ){}	// gotta single step bp over STR
	 if(!bp) return _regExpFail(ms,
			"regExpMatch: HOLDS could not find STR",RE_ERROR_BAD_DFA,stator);
	 dfa++;
	 #if ANDTHENULL
	    if(!strstr((char *)lp, (char *)(bp + 2)))	// strcasestr(3), Xwin
	 #else
ms->eos
	    if(!memmem(lp,strlen((char *)lp), bp + 2, bp[1]))
	 #endif
	    { stator->noHolds = 1; goto fail; }
         break;
      #else
         dfa++; break;		// fallback
      #endif // DO_HOLDS
      case DOTSTAR:			// op_DOTSTAR
      {
      dotStar: ;
         int      sdf = 0;
	 unsigned gid;

	 are = lp;
	 lp  = ms->eos;
	 z   = ms->fors;

         if(!ms->hasRefs){      // back references!
            DotSpan *ds = spanner(ms,dfa);
            sdf = NOTADUP;
            if(ds){     // span exists
               if(ds->begin <= are) goto fail;  // new is subset of old
               if(ds->begin < lp) lp = ds->begin - 1; // start at left edge of old
               if(are < ds->begin) ds->begin = are;   // new left of old
            }else       // create span
               addDotSpan(ms,dfa,are);  // from are to end of text is *mine*
         }

	 gid = ++ms->gid;	// group this branch so I can prune
	 for(; are <= lp; lp--){
	    if(forkk(ms,dfa,lp,bopat,stator,gid,z, sdf))
	       break;		// match found or gid won, stop
	 }
	 goto fail;	// are branches queued, our job is done
      }
      case DOTSTARb:				// op_DOTSTARb
      {
	 #if HAVE_MEMRCHR
	    Byte  c   = *dfa++;
	    char *str = 0, *ep;
	    int	  n   = ms->eos - lp, span = 1, sdf = 0;
	    unsigned gid;

	    if(!(gid = dotsplat(ms,dfa,lp,&n))) goto fail;
	    if(gid==1) sdf = NOTADUP;

	    if(!c){	// DOTSTARb 0 --> look for b
	       if(*dfa==CHR) c    = dfa[1];		// will re-run CHR a
	       else{	     c    = *(str = (char *)&dfa[2]); 
			     span = dfa[1] - ANDTHENULL; 
			     if(n >= span)
			     n   -= (span  - 1);
		   }
	    }

	    gid = ++ms->gid;
	    z   = ms->fors;
	    while(n > 0 && (ep = memrchr(lp,c,n)) ){
	       n = ep - (char *)lp;
	       if(str && memcmp(ep,str,span)) continue; // ep + span <= end of lp
	       if(forkk(ms,dfa,(UChar *)ep,bopat,stator,gid,z, sdf)) break;
	    }//while
	    goto fail;   // .*a match "" -->fail

	 #else // HAVE_MEMRCHR
	    // fallback: do .* the slow and easy way
	    dfa++; goto dotStar;
	 #endif  // HAVE_MEMRCHR
	 break;
      }
      case DOTSTARz:				// op_DOTSTARz
      {
      #if HAVE_MEMRCHR
	 char *dsp_lps[MAX_PREFIXES]  = { 0 };
	 Byte *dspcs		      = dfa + 1;	// DOTSTARz n >abc
	 int   c,i, startPts = 0, psz = dfa[0];
	 int   n = ms->eos - lp,  sdf = 0;
	 char *ptr, **qtr, **pp;
	 unsigned gid, serial = ms->fors;

	 dfa += psz + 2;

	 if(!(gid = dotsplat(ms,dfa,lp,&n))) goto fail;
	 if(gid==1) sdf = NOTADUP;

	 for(startPts = c = 0; c < psz; c++)
	    if( (ptr = memrchr(lp, dspcs[c],n)) ) dsp_lps[startPts++] = ptr;
	 if(!startPts) goto fail;

	 gid = ++ms->gid;

	 while(1){	// serialize and fork prefix points
	    // find right most start point
	    for(ptr = *(pp = dsp_lps), qtr = &dsp_lps[1], i = startPts; 
		     --i; qtr++)
	       if(*qtr && *qtr > ptr) ptr = *(pp = qtr);
	    if(ptr) *pp = memrchr(lp, *ptr, ptr - (char *)lp);
	    else break;	// searched them all

	    if(forkk(ms,dfa,(UChar *)ptr,bopat,stator,gid,serial, sdf)) break;
	 }   
	 goto fail;
      #else // don't HAVE_MEMRCHR
	 // fallback: skip DOTSTARz and do .* the slow and easy way
	 dfa += *dfa + 2; goto dotStar;
      #endif  // HAVE_MEMRCHR
	 break;
      }
      case OIE: ms->oie = 1; break;		// op_OIE
      default: return _regExpFail(ms,"regExpMatch: bad dfa.",RE_ERROR_BAD_DFA,stator);
    }// switch, while
    stator->theEnd = 1;		// hit END
    dfa--;			// point at END in case somebody continues

    // success!
//success:
   stator->dfa = dfa;
   return lp;

fail:
   stator->dfa = dfa;
   return 0;
}

#else // use TAIL_CALLs as gotos to chain ops

    /* A "threaded" version of pmatch().
     * Rather than a big switch on op code values, jump from op code to op
     *   code (computed goto) in the hope the compiler & CPU can optimize
     *   better than a switch.
     * Is it faster? (clang):
     *   Not in my tests, a speed table:
     *   Matching n=100k ("a"*n+"b"*n+"c"*n+"d"*n + "e")*2 == 800,002 chars
     *   Flags: RE_SEARCH, RE_1ST_MATCH
     *   Compiler: clang (v18 x86_64) -O3 on linux
     *           RE			|  tail	|  manx | GNU grep -E / -P
     *   (0a) .*X			| 0.001 | 0.001 | 0.012 / 0.014
     *   (0b) .*.X			| 0.028 | 0.032 | 0.012 / 0.015
     *   (0c) [abcde]X			| 0.016 | 0.020 | 0.012 / 0.013
     *   (1)  .*a.*b.*c.*d		| 0.001 | 0.001 | 0.015 / 0.017
     *   (1b) .*a.*b.*c.*dX		| 0.029 | 0.032 | 0.012 / 0.055
     *   (2)  .*[a_].*[b_].*[c_].*[d_]	| 0.001 | 0.001 | 0.014 / 0.019
     *   (2b) .*[a_].*[b_].*[c_].*[d_]X	| 0.033 | 0.036 | 0.012 / 0.052
     *   (3)  a*a*ab			| 0.001 | 0.001 | 0.013 / --
     *   (3b) a*a*abX			| 0.027 | 0.028 | 0.012 / 0.043
     *   (3c) a*a*abX  RE_SEARCH==0	| 0.017 | 0.018 |  ---
     *   (4)  a*a*bc	 		| 0.014 | 0.014 | 0.014 /12.928
     *   (4b) a*a*bcX	 		| 0.027 | 0.028 | 0.008 / 1.586
     *   (5) .*a.*.*bcX 	!!!	| 0.044 | 0.051 | 0.012 /13.812
     *   (6)  a*b*c*d*			| 0.001 | 0.001 | 0.012
     *   (6b) a*b*c*d*X			| 0.042 | 0.043 | 0.012
     *   (6c) (a|b)a*b*c*d*X		| 0.065 | 0.073 | 0.012 / 0.014
     *   (7)  (?:aaaa)*(?:bbbb)*(?:cccc)*(?:dddd)*
     *   				| 0.003 | 0.002 | 0.007 / 0.020
     *   (7b) (?:aaaa)*(?:bbbb)*(?:cccc)*(?:dddd)*X
     *   				| 0.070 | 0.075 | 0.012 /31.34
     *   (7c) (?:aaaa)*(?:bbbb)*(?:cccc)*(?:dddd)*e$
     *   				| 0.039 | 0.041 | 0.020 /35.90
     *   (8)  (a|b)(?:aaaa)*(?:bbbb)*(?:cccc)*(?:dddd)*$
     *   				| 0.001 | 0.001 | 0.007 / 0.017
     *   (8b) (a|b)(?:aaaa)*(?:bbbb)*(?:cccc)*(?:dddd)*X$
     *   				| 0.074 | 0.069 | 0.006 /27.62
     *   (9)  (a+b)*(b+c)*(c+d)*(d+e)*	| 0.001 | 0.001 | 0.012 / 0.014
     *   (9b) (a+b)*(b+c)*(c+d)*(d+e)*X	| 0.106 | 0.129 | 0.012 /37.98
     *   (??) (aa|a)*c			|       |       | 0.012 / *
     *   * --> "exceeded PCRE's backtracking limit"
     *   X is to force a fail, which is the worst case complete search.
     *   Does not includes regExpCompile time
     *   (0) is the time it takes to scan every character once (or twice).
     *     ".*X" scans backwards (for X) with memrchr (op_DOTSTARb). ".*.X"
     *     walks backwards (op_DOTSTAR), "[abcde]X" scans forwards with
     *     memchr (PREFIX).
     *   # Fibers makes a [smallish] difference
     *   20 Fibers, count matters, maybe 0.010s @ 5
     *   RE_SEARCH | RE_1ST_MATCH so I can compare to grep.
     *   grep having same time match/no match indicates Thompson VM?
     *   Use "grep -P" for PCRE, for support of expressions I use elsewhere
     *   (1,2,4) RE_SEARCH is noop as .* says once is enough
     *       (3) lots of non-tail overhead
     *   GCC is ~15-20% slower (than clang) (0.01 - 0.08 sec) (both !tail)

     *   n:=19; var r = RegExp( "a?"*n + "a"*n ); 
     *       with 500k loop of match("a"*n) same time (0.104sec)
     *   A test of 268 byte dfa and a [big] loop of just matching shows no
     *   difference. 
     *   Search for phone # at end of 100k file, see comment up top: no diff
     *   No fiber test was a tiny bit faster.
     *   Or the compiler can optimize the switch to match this.
     *   I have seen large (~30%) improvements in a switch --> tail
     *     call conversion in aother (larger) VM I wrote.
     *   And it (the tail call version) is quite a bit bigger (~13k)

     * I do like debugging the ops better than the switch although GDB gets
     *   really confused about parameters.
     */

#define OP_ARG_LIST  MotherShip *ms, Byte *dfa, UChar *lp, \
	     char *bopat[], Stator *stator

#define OP_ARGS	     ms, dfa,     lp, bopat,stator
#define OP_ARGSP     ms, dfa + 1, lp, bopat,stator

#define _H_ 
//#define _H_ [[clang::preserve_none]]	// clang v19, I'm running v18

#define OP_SIG(opName) _H_ static UChar *opName(OP_ARG_LIST)

typedef UChar *(*OpAddr)(OP_ARG_LIST);
static _H_ OpAddr re_ops[];		// jump table

    // jump/goto to next op:
#define JMP_NEXT_OP() TAIL_CALL(re_ops[*dfa],OP_ARGSP)
#define GOTO_OP(op)   TAIL_CALL(op,          OP_ARGS )

OP_SIG(pmatch){ JMP_NEXT_OP(); }
//static UChar *pmatch(OP_ARG_LIST){ return re_ops[*dfa](OP_ARGSP); }  // _H_

OP_SIG(op_success){ stator->dfa = dfa; return lp; } // usually: point to next op
OP_SIG(op_fail)   { stator->dfa = dfa; return  0; }
OP_SIG(op_END) { stator->theEnd = 1; dfa--; GOTO_OP(op_success); }
OP_SIG(op_CHR) { if(!CEQ( *lp++,*dfa++))    GOTO_OP(op_fail); JMP_NEXT_OP(); }
OP_SIG(op_CHRi){ if(!CEQi(*dfa++,*lp++))    GOTO_OP(op_fail); JMP_NEXT_OP(); }
OP_SIG(op_STR) {
   int n = *dfa++, s;
   /* memcmp (49s) is faster than strncmp (53s), both can be slow
    * A simple char by char loop is almost twice as fast (4 chars): 29s vs 49
    *   Even 4 CHRs is faster (35s)
    * This really matters when you do it millions of times
    * Spans make it pretty much a BFD but something to think about - 
    *   maybe short STR?
    */
   #if ANDTHENULL
      s = memcmp(dfa, lp, n - 1);
      //s = strncmp((char *)dfa, (char *)lp, n - 1);   // strncasecmp(3), _strnicmp(win)
      //int k = n - 1; s = 0; for(Byte *d = dfa, *l = lp; k--; d++,l++) if(*d!=*l){ s = 1; break; }
      lp += n - 1;
   #else
      //for(ep = lp, s = n, bp = dfa; s-- && *lp && CEQ(*ep++,*bp++); ) ;
      //s++;	// want s==-1
      /* Assumption: memcmp() is linear (as indicated by man(3)).
       * If STR is longer than what is left in text, won't run off end
       * of text because '\0' won't match.  Otherwise: */
      //if(pat + n >= endLp) GOTO_OP(op_fail); // STR longer than remaining text
      s = memcmp(dfa,lp,n);
      lp += n;
   #endif // ANDTHENULL
   dfa += n; 
   if(s) GOTO_OP(op_fail);
   JMP_NEXT_OP();
}
  // Hmmm, looks like in several engines, . doesn't match \n unless flag: DOTALL
OP_SIG(op_ANY){ if(*lp++ == '\0') GOTO_OP(op_fail); JMP_NEXT_OP(); }
OP_SIG(op_SET){
   char c = *lp++;
   int  s = !ISINSET(dfa,c);	// ISINSET(dfa,0) is 0 since can't CHSET(0)
   dfa   += BITBLK;
   if(s) GOTO_OP(op_fail);
   JMP_NEXT_OP();
}
OP_SIG(op_NSET){
   char c;
   int  s = ( (c = *lp++) == '\0' || ISINSET(dfa,c) );
   dfa   += BITBLK;
   if(s) GOTO_OP(op_fail);
   JMP_NEXT_OP();
}
OP_SIG(op_BOT){
   int n	   = *dfa++;
   bopat[n]	   = (char *)lp;
   EOPAT(bopat)[n] = 0; // OR can reopen tags, slam the door
   JMP_NEXT_OP();
}
OP_SIG(op_EOT){ EOPAT(bopat)[*dfa++] = (char *)lp; JMP_NEXT_OP();
}
OP_SIG(op_REF){				// REF 1-9
   char *bp, *ep;	// beginning and ending of subpat
   int    n = *dfa++;
   bp = bopat[n]; ep = EOPAT(bopat)[n];
   	/* OR may not have set a referenced tag: (?:(a)|b)\1) match(b)
	 *    In that case, doNode() has cleared the tag
	 * "(a.)*\1" match(abc) forks two Fibers:
	 *    "\1" match(c) \1=="ab" and "\1" match(abc) \1 not set
	 *    !!!??? is there a way for the compiler to say "no tag, no match"? at clo time?
	 */
   if(!bp || !ep)
      { DEBUGCODE( printf("NULL ref value: \\%d\n",n); ) GOTO_OP(op_fail); } 
#if 0
   while(bp < ep) if(*bp++ != *lp++) GOTO_OP(op_fail);
#else	// the hope is that this is faster but usually really short
   n = ep - bp;
   if(memcmp(bp,lp,n)) GOTO_OP(op_fail);
   lp += n;
#endif

   JMP_NEXT_OP();
}

OP_SIG(op_EOL){		// EOL END or EOL AORB ..  if not in tag/node
   if(*lp != '\0') GOTO_OP(op_fail);
   JMP_NEXT_OP();		// next op: END or AORB
}
	//!!!RE_MID
OP_SIG(op_BOL){ if(lp!=ms->bol)  GOTO_OP(op_fail);	 JMP_NEXT_OP(); }
OP_SIG(op_DIGIT)
   { if(!*lp || !isdigit(*lp++)) GOTO_OP(op_fail);	 JMP_NEXT_OP(); }
OP_SIG(op_N_DIGIT)
   { if(!*lp ||  isdigit(*lp++)) GOTO_OP(op_fail);	 JMP_NEXT_OP(); }
OP_SIG(op_SPACE)
   { if(!*lp || !isspace(*lp++)) GOTO_OP(op_fail);	 JMP_NEXT_OP(); }
OP_SIG(op_N_SPACE)
   { if(!*lp ||  isspace(*lp++)) GOTO_OP(op_fail);	 JMP_NEXT_OP(); }
OP_SIG(op_ALPHA)
   { if(!*lp || !IS_WORD(*lp))   GOTO_OP(op_fail); lp++; JMP_NEXT_OP(); }
OP_SIG(op_N_ALPHA)
   { if(!*lp ||  IS_WORD(*lp))   GOTO_OP(op_fail); lp++; JMP_NEXT_OP(); }
OP_SIG(op_BOW){
   if(!(lp != ms->bol && IS_WORD(lp[-1])) && IS_WORD(*lp)) JMP_NEXT_OP();
   GOTO_OP(op_fail);
}
OP_SIG(op_EOW){		// 'w\0' is OK here
   if((lp != ms->bol && IS_WORD(lp[-1])) && !IS_WORD(*lp)) JMP_NEXT_OP();
   GOTO_OP(op_fail);
}
#if 0
OP_SIG(op_WB){	// "\b": word boundary: (?<=\W)(?=\W)|(?<=\w)(?=\w)
   if(!(lp != ms->bol && IS_WORD(lp[-1])) &&  IS_WORD(*lp)) JMP_NEXT_OP();
   if( (lp != ms->bol && IS_WORD(lp[-1])) && !IS_WORD(*lp)) JMP_NEXT_OP();
   GOTO_OP(op_fail);
}
#endif

OP_SIG(op_AORB){	// <tag count><hops to sibling OR>
	/* Reached OR == match success == done with Node or match
	 * A spring board out of Node
	 *  OLD:       ^ .. AORB 0 .. AORB 0 ..().. $	    tag == 0
	 * .. NODE BOT n .. AORB n .. AORB n ..().. EOT n EDON .. tag == n
	 * .. NODE       .. AORB 0 .. AORB 0 ..()..       EDON .. tag cosmetic
	 * The hard way (if tagged):
	 *    Hop over remaining sibling ORs
	 *    Skip to EOT n (if in node, don't leave node)
	 *    Continue, tag will be closed at EOT
	 * The easy way:
	 *    Close tag n == EOT n (if tag is not cosmetic)
	 *    Skip to matching EDON (assume intervening Nodes).
	 *    Continue.
	 */
   DEBUGCODE( printf("OR1: %ld: tags(%d) Hops(%d)\n",DFA_ADDR(ms,dfa) - 1,*dfa,dfa[1]); )
   if(*dfa)	// 0 is a flag/place holder, tag 0 is set upstairs
      EOPAT(bopat)[*dfa] = (char *)lp;	// close my tag: EOT n
   if(!(dfa = dfaScanForward(dfa + 2,EDON,1,0)))
      return _regExpFail(ms,"regExpMatch: AORB: No EDON.",RE_ERROR_BAD_DFA,stator);
   DEBUGCODE( printf("OR2: jumped to %ld\n",DFA_ADDR(ms,dfa)); )
   //JMP_NEXT_OP();	// --> EDON, == dfa++; GOTO_OP(op_EDON)
   dfa++; JMP_NEXT_OP();  // EDON == no-op so skip it
}
OP_SIG(op_NODE){
   lp  = doNode(ms,dfa,lp,bopat,stator,0);
   dfa = stator->dfa;
   if(lp) JMP_NEXT_OP();
   //if(!lp) GOTO_OP(op_fail); JMP_NEXT_OP();		// next op: EDON + 1
   GOTO_OP(op_fail);	// doNode() forks
}
//OP_SIG(op_EDON){ stator->edon = 1; GOTO_OP(op_success); }
OP_SIG(op_EDON){ JMP_NEXT_OP(); }    // flowed off the end of last OR

    /* Handle * + sometimes ? {}
     * are --> first match, lp --> last match. are==lp == one Fiber
     * We'll queue all matches of the branches and let pullThread() figure
     *   out which (if any) wins.
     * Queue matcheses in order we want to win (ie the greedy ones first):
     *   Longest match wins, priorty greedy 
     * We should assume that GC will run some Fibers before all are queued
     *   ie if more branches than available Fibers.
     *   We should also assume that we'll queue all our branches and one of
     *   those branches will queue its branches, ie queue order matters:
     *      var r=RegExp("(.+)(.+)"); r.search("abcd");
     *   has many longest matches (==4), many of which can be queued before
     *   any run.
     * We are playing by greedy/longest match wins rules so:
     *   If GC happens before we finish fork()ing:
     *   -If a Fiber matches, pullThread() might determine it is the
     *      longest match. We are done.
     *   -If any of our queued matches match:
     *   -We queued greedyest branch first so:
     *   -That match is a "better" match than any possible following match so:
     *   -done.  Seems to work but cost is too high - in my tests this case
     *      is very rare (twice in 580 tests). And those tests are poor.
     *      Pruning in pullThread() works much better, often the Fibers run
     *      after op_fork() is done.
     * Always fail, even if fork() finds the match as that match is a
     *   different Fiber, *we* didn't match.
     * It would be nice if to just carry on for one of the branches,
     *   avoiding a fork, ie forking all the eagar-er branches and
     *   continuing the greediest match but that fails if there is a GC as
     *   then the already forked branches now have higher priorty than the
     *   greediest. And can't continue the eagar-est branch as that would be
     *   the hightest priorty as it is still running (ie not queued).
     * Note: this can be repeatative/recursive: (a*)?b*: CLOMN (?) calls
     *   gliderGunN (for (a*)?) which calls CLO (for a*) to find range and
     *   calls it again to set tags.
     * Nasty: a*a*abX match a"*n + "b"*n, n=10_000  spans don't help 
     *   RE_SEARCH: n=500 slow (~300x). Here spans are same time as !RE_SEARCH
     *   a*a*ab (match) is fast because of quick match.
     * Nasty2: a*[ab]*[bc]*[cd]*X
     * Note: calling pmatch to establish clo range is *not* fast which makes
     *   spans in op_fork slow but fast when move to op_CLO. Which is a
     *   PINTA to manage logistics.
     *   a*b+abX fast @100k (PACMAN) but slow RE_SEARCH if span checking in
     *   op_fork. Moving span checking to op_CLO is massive (walking 200k
     *   (PREFIX)/span fail takes quite a bit more time than initial search
     *   of 800k).
     *   
     * "a*"  match "aaaaaaaaabbbcccc"
     *      ms->are ^    lp  ^
     */
OP_SIG(op_fork){
   UChar   *are = ms->are;
   unsigned gid, serial = ms->fors;

   if(are==lp) JMP_NEXT_OP(); // a* match "b": no matches, don't fork, carry on

   gid = ++ms->gid;	// group this branch so I can prune
   for(; are <= lp; lp--)
      if(forkk(ms,dfa,lp,bopat,stator,gid,serial, SUPERDUPER))
	 break; // match found, stop
//when CLOMN adds spans
//      if(forkk(ms,dfa,lp,bopat,stator,gid,0, NOTADUP)) break; // match found, stop

   GOTO_OP(op_fail);	// are branches queued, our job is done
}
OP_SIG(op_CLO){ // both CLO:[5] (*: none or more) & CLOP:[6] (+: one or more)
   		// CLO ANY|CHR|SET ... END
   UChar   *are = lp, *ep, *es = ms->eos;
   int      sz  = ANYSKIP, c, clop = (dfa[-1]==CLOP), f;
   DfaSpan *ds = 0;
   int      pacman = ms->pacman; ms->pacman = 0;	// for this op only

   /* gliderGun* can call twice for same DFA (match & set tags)
    * Spans:
    *  -For spans of single character closures, it doesn't matter where/when
    *   a match starts (looking at you OR & PREFIX). PACMAN is multi-char,
    *   and, just like in (aaa)*, it matters a lot. But not for PREFIX
    *   (monotonically increasing start points [starting in the middle of a
    *   pacspan] will always have the same end point so an earlier start
    *   point was the winner). 
    *   For closures that back into this span, same thing: greedy wins and
    *   greedest was run first. This requires the GC scheduler to behave
    *   itself.
    *   OR can drop start points into the middle of the pacspan with no
    *   previous winner. Which is bad, see below.
    *  -PACMAN can extend into the existing span. Which is fine, if the
    *   existing span didn't win, and this start point reaches the [left]
    *   edge of the span, it will fail also.
    *  -PACMAN suffers from out of order queuing due to GC since it then
    *   does not visit every character in the span. Fixing forkk fixed this.
    *  -If I had implmented spans first, I probably would have not [needed
    *   to] implmented PACMAN. Other than it enables (a*)*
    *   The trade off is, for REs like .*a*b and/or RE_SEARCH:
    *    -spans:  have to fork for every character in span, but only ONCE. 
    *    -PACMAN: first few passes are faster: no forks, suck up characters
    *     and goto next op. But having to do it again and again and just
    *     like using strlen() (in DOTSTAR) that can get really slow.
    *     It is death [match]:   a*a*abX  vs  a*a*bcX  --> 0.027s vs 60s
    *     (two spans vs one, second a* is PACMAN).
    *     Fixing forkk results in PACMAN [using spans] time dropping to
    *       0.027s, ho hum but fibers dropping from 305,885 to 200,002
    *     BUT not if OR as those can still be out of order.
    *  -OR: Bugger. The problem is OR can create disjoint spans:
    *     "(1|2|w)" -->  ---|- 2 -|--|- w -|- 1 -|---
    *     1 sets span 1, 2 extends left edge of span to cover w so w (the
    *     winner) isn't run. 
    *     -I could reorder clauses shortest (or longest ala closures) first
    *      (using serial to maintain priorty), then things just work. Except
    *      I don't know length until after the span is set.
    *     -Use tagged spans. Gets big fast for cascading ORs and serial
    *      propagatation is dodgy.
    *     -Use multiple entries for disjoint spans. Use heuristics to
    *      control growth. This seems to work well but adds a lot of
    *      overhead.
    *     -See mergeSpan
    *  -Back references: Like .*, not a problem, same as PACMAN
    */
   if(!ms->nospan && *dfa != BOT)
      if(!addDfaSpan(ms,dfa,&ds,&lp,&es, ms->fors)) GOTO_OP(op_fail);

   switch(*dfa){	// want: whileOp(re_ops[*dfa]) with 1 fcn call
#if 0
      case ANY:     lp = ms->eos;		      break;
      case DIGIT:   while( isdigit(*lp))	lp++; break;
      case N_DIGIT: while(!isdigit(*lp) && *lp) lp++; break;
      case SPACE:   while( isspace(*lp))	lp++; break;
      case N_SPACE: while(!isspace(*lp) && *lp) lp++; break;
      case ALPHA:   while( IS_WORD(*lp))	lp++; break;
      case N_ALPHA: while(!IS_WORD(*lp) && *lp) lp++; break;
      case CHR:
	 c = dfa[1];	// we know c != '\0', *lp can be
	 while(CEQ(*lp,c)) lp++;
	 sz = CHRSKIP;
	 break;
      case SET: 	// repeat SET bittab END
	 while(*lp && (ep = op_SET(OP_ARGSP))) lp = ep;
	 sz = SETSKIP;
	 break;
      case NSET:
	 while(*lp && (ep = op_NSET(OP_ARGSP))) lp = ep;
	 sz = SETSKIP;
	 break;
#else
      case ANY:     lp = ms->eos;				 break;
      case DIGIT:   while(lp < es &&  isdigit(*lp))	   lp++; break;
      case N_DIGIT: while(lp < es && !isdigit(*lp) && *lp) lp++; break;
      case SPACE:   while(lp < es &&  isspace(*lp))	   lp++; break;
      case N_SPACE: while(lp < es && !isspace(*lp) && *lp) lp++; break;
      case ALPHA:   while(lp < es &&  IS_WORD(*lp))	   lp++; break;
      case N_ALPHA: while(lp < es && !IS_WORD(*lp) && *lp) lp++; break;
      case CHR:
	 c = dfa[1]; sz = CHRSKIP;
	 while(lp < es && CEQ(c,*lp)) lp++;
	 break;
      case CHRi:
	 c = dfa[1]; sz = CHRSKIP;
	 while(lp < es && CEQi(c,*lp)) lp++;
	 break;
      case SET: 	// repeat SET bittab END
	 while(lp < es && (ep = op_SET(OP_ARGSP)))  lp = ep;
	 sz = SETSKIP;
	 break;
      case NSET:
	 while(lp < es && (ep = op_NSET(OP_ARGSP))) lp = ep;
	 sz = SETSKIP;
	 break;
#endif
      #if 0
      case REF: 	// repeat REF n END
	 while(*lp && (ep = op_REF(OP_ARGSP))) lp = ep;
	 sz = CHRSKIP;
	 break;
      #endif
      case BOT: 
         // (ab)+ -->PACMAN CLOP BOT flags==5 sz==9 BOT n CHR a CHR b EOT n END
	 // Flags: 1 (PACMAN), 2 (wide), 4 (contains non-cosmetic tags)
	 f      = dfa[1];	// flags
	 sz     = dfa[2];	// size
	 dfa   += 3;
	 pacman = (f & CLO_PACMAN); // only way to test is to examine DFA or if forks

	 if(*dfa==NODE){
	 #if PAYLOAD
	    if(c) doNode( ms,dfa + 1,lp,bopat,stator, (clop ? 1 : 2));
	    else if(nodeGlider(ms,dfa,   &lp,bopat,stator, dfa + sz, clop,pacman))
			{ dfa += sz; JMP_NEXT_OP(); }
	 #else
	    if(nodeGlider(ms,dfa,&lp,bopat,stator, dfa + sz, clop,pacman))
	       { dfa += sz; JMP_NEXT_OP(); }
	 #endif
	 }else{
	    if(clop) lp = pmatch(OP_ARGS); // a+ == aa*    ??????????? span
	    if(f & CLO_ONE) ms->clo1 = 1;	// grease
	    c =  (f & CLO_VWIDTH);	// wide
	    f = ((f & CLO_TAGS) && !ms->notags);	// noncosmo tags
	    if(lp && (c ? widerGlider(ms,dfa,&lp,bopat,stator, dfa + sz,f)
			: gliderGun(  ms,dfa,&lp,bopat,stator, dfa + sz,f,pacman) ))
		{ dfa += sz; JMP_NEXT_OP(); }
	 }
	 GOTO_OP(op_fail);	// are branches queued, our job is done
	 break;
      default:
	 return _regExpFail(ms,"regExpMatch: closure: bad dfa.",RE_ERROR_BAD_DFA,stator);
   }
   dfa += sz;

   if(clop){	// CLOP: zero matches --> fail else skip that case
      if(are==lp) GOTO_OP(op_fail);
      are++; 
   }

#if 0
   if(ds){
      if(ms->fors){ if(are != lp) mergeSpan(ms,ds,are,lp,0); }
      else if(lp > ds->end) ds->end = lp;		// extend span
   }
#else
   if(ds){
      if(ms->fors){ if(are != lp) mergeSpan(ms,ds,are,lp,0); }
      else if(lp > ds->end)	// extend span
	     if(*(ds->end = lp)) ds->end++;	// minimal, if any, benefit
   }
#endif

   // Here it would be nice to know if there are STRs in the "main" path
   // so I could fail early. Then again, HOLDs should have checked that.

   // PACMAN means a*b doesn't fork and fail a zillion times vs just
   // continuing at "b" (as there are no other choices).
   if(pacman) JMP_NEXT_OP();	// a*b, we have consumed all "a"s

   ms->are = are; GOTO_OP(op_fork);
}
    /* []: {m,n} CLOMN m n ANY|CHR| ... ...
     * {n}	 match exactly n times == {n,n}
     * {min,0}	 match min or more times. 0 is magic
     * {,max} 	 match up to max times == {0,max}
     * {0,max}   match "at most" max times.
     * {min,max} match at least min times, but not more than max times.
     * {0,0}	 Disallowed
     * Compiler enforces m<=n
     * x* y+ z? is equivalent to x{0,} y{1,} z{0,1}.
     * m,n : one byte each
     * 
     * Both CLOMN:[8] ({m,n}) & ONE:[7] (? none or one)
     * CLOMN M N <dfa> END
     * ONE <dfa> END --> CLOMN 0 1 <dfa>
     * CLOMN M N BOT flags sz dfa END  : (abc){M,N}
     * 
     * Spans: a*a{2,}a is the same as a*PACMAN(a*)a*a   "aaa"
     * As I add to a span here, I'm covering what a* wants: "aaa" -->
     *   span[$,$]/"", ["a",$]/"a", ["aa",$]/"aa" , ["aaa",$]/"aaa" --> 
     *   CLO ["aaa",$]/"a" and "a" is in the span
     *   One fix would be seperate spans for CLO &  CLOMN.
     * 
     * It sure would have been a lot less code to compile *+ as CLOMN ala
     *   ONE although I use CLO as a fallback and CLOMN doesn't handle (a|b){}
     *   A quick test shows it works.
     */
OP_SIG(op_CLOMN){
   UChar     *ep, *tp, *are, *es = ms->eos; 	// for M==0
   int        c, sz = ANYSKIP, M,N, star = 0, i, op, Z, flags;
   OpAddr _H_ opaddr;
   Byte	     *efa;
// DfaSpan   *ds = 0;
   int        pacman = ms->pacman; ms->pacman = 0;

   if(dfa[-1]==ONE){ M = 0;      N = 1;	     op = dfa[0]; c = dfa[1]; }
   else		   { M = dfa[0]; N = dfa[1]; op = dfa[2]; c = dfa[3]; dfa += 2;
      		     if(N==0){ star = 1; N = M; }
		   }
   Z = N;
   if(op==SET) opaddr = op_SET; else if(op==NSET) opaddr = op_NSET;
   if(op==BOT){
      flags = dfa[1];
      sz    = dfa[2];
      dfa  += 3;
      efa   = dfa;	// because I increment dfa below
      Z     = M;	// then let gliderGunN do the rest [of the matches]
   }
#if 0	//!!!???? -2 Russ??
   else
      if(!pacman && !ms->nospan){
ms->nospan = 0;
         if(!addDfaSpan(ms,dfa,&ds,&lp,&es,0)) GOTO_OP(op_fail);
es--;
      }
#endif

//   for(are = tp = lp, i = 0; i < Z && *lp; i++){
   for(are = tp = lp, i = 0; i < Z && lp < es; i++){
      switch(op){  // I assume while(switch) is faster than while(pmatch())
	 case ANY:     			 lp++; break;
	 case DIGIT:   if( isdigit(*lp)) lp++; break;
	 case N_DIGIT: if(!isdigit(*lp)) lp++; break;
	 case SPACE:   if( isspace(*lp)) lp++; break;
	 case N_SPACE: if(!isspace(*lp)) lp++; break;
	 case ALPHA:   if( IS_WORD(*lp)) lp++; break;
	 case N_ALPHA: if(!IS_WORD(*lp)) lp++; break;
	 case CHR:
	    if(CEQ(c,*lp)) lp++;	// we know c != '\0'
	    sz = CHRSKIP;
	    break;
	 case CHRi:
	    if(CEQi(c,*lp)) lp++;	// we know c != '\0'
	    sz = CHRSKIP;
	    break;
	 case SET: case NSET: 	// repeat SET bittab END
	    if( (ep = opaddr(OP_ARGSP)) ) lp = ep;
	    sz = SETSKIP;
	    break;
	 case BOT:
	    if( (ep = pmatch(OP_ARGS)) ) lp = ep;
	    break;
	 default:
	    return _regExpFail(ms,
	       "regExpMatch: {} closure: bad dfa.",RE_ERROR_BAD_DFA,stator);
     }//switch
     if(tp!=lp) tp  = lp;     // successful match
     else	break;	     // match fail
     if(i<M)	are = lp;   // first M matches are required, next are optional
   }//for
   if(i < M) GOTO_OP(op_fail);	// < min matches

   if(i==0 && sz==ANYSKIP && op!=BOT) // switch maybe not done, skip size unknown
      sz = (dfaScanForward(dfa,END,0,0) - dfa + 1);

   if(i==M && !*lp){ 
//if(ds){ if(lp > ds->end) ds->end = lp; }
dfa += sz; JMP_NEXT_OP(); }   //  {m,n}: only m matches

   if(star && op!=BOT){	// a{2,}, N=2 == aaa* == aa+, have consumed aa
      ms->pacman = pacman;
      GOTO_OP(op_CLO);	// fork a*, dfa --> CHR a, have consumed N "a"s
   }

//if(ds){ if(lp > ds->end) ds->end = lp; }

   dfa += sz;	// next op

   if(M==N && !star) JMP_NEXT_OP();  // {n} & matched n

   if(op==BOT){ // (abc){M,N}, matched M instances, now fork N - M more
      int wide = (flags & CLO_VWIDTH);
      c	       = (flags & CLO_TAGS) && !ms->notags;
      pacman   = (flags & CLO_PACMAN);
      lp       = are;		// in case of PACMAN
      if(star) i = wide ? widerGlider( ms,efa,&lp,bopat,stator,dfa,    c):
			  gliderGun(   ms,efa,&lp,bopat,stator,dfa,    c,pacman);
      else     i = wide ? widerGliderN(ms,efa,&lp,bopat,stator,dfa,N-M,c):
			  gliderGunN(  ms,efa,&lp,bopat,stator,dfa,N-M,c,pacman);
      if(i) JMP_NEXT_OP();
      GOTO_OP(op_fail);	// are branches queued, our job is done
   }

   if(pacman) JMP_NEXT_OP();
   ms->are = are; GOTO_OP(op_fork);
}
OP_SIG(op_PACMAN){
   /* PACMAN CLO|CLOP|ONE|CLOMN ..  tell closure to consume, !fork
    * Signal to *next* op 
    * This needs to reset before this Fiber yields so it can not be used by
    *   another Fiber. Setting a global resource.
    */
   ms->pacman = 1;	// do this a billion times and it adds up
   JMP_NEXT_OP();
}
OP_SIG(op_HOLDS){	// HOLDS hops-to-STR (base 1 in this Node)
#if DO_HOLDS		//!!!??? only do this if searching?
   Byte *bp;
   int   n;

   for(n = *dfa, bp = dfa + 1; (bp = dfaScanForward(bp,STR,1,0)) && --n;
       bp += (bp[1] + 2) ){}	// gotta single step bp over STR
   if(!bp) return _regExpFail(ms,
		     "regExpMatch: HOLDS could not find STR",RE_ERROR_BAD_DFA,stator);
   dfa++;
   #if ANDTHENULL
      if(!strstr((char *)lp, (char *)(bp + 2)))	// strcasestr(3), Xwin
   #else
ms->eos
      if(!memmem(lp,strlen((char *)lp), bp + 2, bp[1]))
   #endif
      { stator->noHolds = 1; GOTO_OP(op_fail); }
   JMP_NEXT_OP();
#else		// fallback
   dfa++; JMP_NEXT_OP();
#endif // DO_HOLDS
}

OP_SIG(op_DOTSTAR){	// .*[ab], .*. --> DOTSTAR, a variant of op_fork
   UChar   *are = lp;
   int      sdf = 0;	// span dup flag
   unsigned gid, serial = ms->fors;

   lp = ms->eos;

   if(!ms->hasRefs){	// back references!
      DotSpan *ds = spanner(ms,dfa);
      sdf = NOTADUP;	// 35+% speed up  .*[a_].*[b_].*[c_].*[d_]X  800k text
      if(ds){	// span exists
	 if(ds->begin <= are) GOTO_OP(op_fail);	// new is subset of old
	 if(ds->begin < lp) lp = ds->begin - 1; // start at left edge of old
	 if(are < ds->begin) ds->begin = are;   // new left of old
      }else	// create span
	 addDotSpan(ms,dfa,are);	// from are to end of text is *mine*
   }

   gid = ++ms->gid;	// group this branch so I can prune

#if 1
   for(; are <= lp; lp--){
      if(forkk(ms,dfa,lp,bopat,stator,gid,serial, sdf))
	 break;		// match found or gid won, stop
   }
#else	// use gid < winningGID, have to fix eagar wins if same GID
   for(; are <= lp; are++){ // if I can make this work, can fork eagar
      if(forkk(ms,dfa,are,bopat,stator,gid,serial, sdf))
	 break;		// match found or gid won, stop
   }
#endif
   GOTO_OP(op_fail);	// are branches queued, our job is done
}

   // .*b   --> DOTSTARb 0 CHR b | DOTSTARb 0 STR n text
   // .*(b) --> DOTSTARb b
   /* Scan to farthest a, fork, next farthest, fork, ..
    * "(.*this |.*that )" match "well that went well"  (len == 19)
    *    Before: 38 Fibers, After: 7 Fibers (3 "t"s in text)
    * .*a match aaaaaaaaaaaaaaaaaa  same either way: fork until GC, done
    * A strpbrk reverse would be nice for .*(a|b), .*[a-z], .*\d, etc
    *   Would DOTSTAR 0 DOTSTAR 1 .. DOTSTAR 9 work? DOTSTAR 10 1234567890
    *   *.(a|b) ??--> DOTSTAR 2 ab
    * Note: .+ --> ..* so .+ gets DOTSTAR for free
    * !!!ARG: .*a.*b  match aaaaaaaaaaaaaaaaaaaabcd  --> dead lock
    *   The problem is DOTSTAR [!terminal] DOTSTAR 
    *      (ie "a"*n + "b" stops on first GC)
    *   !DOTSTAR dead locks with a lot more a's: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaabcd
    *      match("a"*n + "b"*n + "c")
    *   Worst case: .*a.*bX, which forces search entire tree.
    *   A GC before deadlock might fix the problem in this case. It does but
    *   causes dead lock in other cases. GC before the Fiber pool is full
    *   works (headroom of # active closures + 1).
    *   # of Fibers is quadratic because it blows out the dup check space.
    *   DFA spans fixes.
    * I was forced, *forced* I tell you, to move span checking here as there
    *   can be an enomous number of false positives (millions) and calling
    *   forkk with them (so it could span check) absolutely killed
    *   performance.
    * Performance note: zillions (800k) calls to strlen(800k) is really
    *   slooooow. As in several seconds.
    * Not checking for dups (in forkk(), I know there can't be any) is ~45%
    *   faster: .*a.*b.*c.*dX n=100k ("a"*n+"b"*n+"c"*n+"d"*n + "e")*2
    * A span may only include the start of a string: "DOTSTARb Name" and
    *   the span is "N" of Name="April"
    */
OP_SIG(op_DOTSTARb){
#if HAVE_MEMRCHR
   Byte	    c   = *dfa++;	// a or 0 (== *dfa == CHR | STR)
   char	   *str = 0, *ep;
   int	    n   = ms->eos - lp, span = 1, sdf = 0;
   unsigned gid, serial = ms->fors;

#if 0	// I've left this here for posterity and testing
   if(!ms->hasRefs){	// back references!
      DotSpan *ds = spanner(ms,dfa); // does span exist?  caching doesn't help
      sdf = NOTADUP;		// 35+% speed up  .*a.*b.*c.*dX  800k text
      if(ds){	// span exists
	 if(ds->begin <= lp) GOTO_OP(op_fail);  // new is subset of old, lp<begin
	 n = ds->begin - lp;
	 if(lp < ds->begin) ds->begin = lp;   // new left of old
      }else	// create span, happens once per DFA
	 ds = addDotSpan(ms,dfa,lp); // to end of text is *mine*
   }
#else
   if(!(gid = dotsplat(ms,dfa,lp,&n))) GOTO_OP(op_fail);
   if(gid==1) sdf = NOTADUP;	// 35% speed up  ".*a.*b.*c.*dX"  800k text
#endif

   if(!c){	// DOTSTARb 0 --> look for b
   #if 0
      if(*dfa==REF){
	 c    = dfa[1];
	 str  = bopat[c];		// probably need some sanity checks
	 span = eopat[c] - str;
	 n   -= (span - 1);
	 c    = *str;
      }else
   #endif
      if(*dfa==CHR) c    = dfa[1];		// will re-run CHR a
      else{	    c    = *(str = (char *)&dfa[2]); 
		    span = dfa[1] - ANDTHENULL; 
		    if(n >= span)
		      n -= (span  - 1); // don't look at last span chrs == STR
	  }
   }

//!!!??? memcmp STR off end of text?
   gid = ++ms->gid;
   while(n > 0 && (ep = memrchr(lp,c,n)) ){
      n = ep - (char *)lp;
      if(str && memcmp(ep,str,span)) continue; // ep + span <= end of lp
      if(forkk(ms,dfa,(UChar *)ep,bopat,stator,gid,serial, sdf)) break;
   }//while
   GOTO_OP(op_fail);   // .*a match "" -->fail

#else // don't HAVE_MEMRCHR
   // fallback: do .* the slow and easy way
//!!!??? loop backwards checking for c
   dfa++; GOTO_OP(op_DOTSTAR);
#endif  // HAVE_MEMRCHR
}

OP_SIG(op_DOTSTARz){	// op_DOTSTARz: PREFIX in reverse
#if HAVE_MEMRCHR
   char *dsp_lps[MAX_PREFIXES]	= { 0 };
   Byte *dspcs			= dfa + 1;	// DOTSTARz n >abc
   int   c,i, startPts = 0, psz	= dfa[0];
   int   n = ms->eos - lp, sdf  = 0;
   char *ptr, **qtr, **pp;
   unsigned gid, serial = ms->fors;

   dfa += psz + 2;

#if 0
   if(!ms->hasRefs){	// back references!
      DotSpan *ds = spanner(ms,dfa);
      sdf = NOTADUP;
      if(ds){	// span exists
	 if(ds->begin <= lp) GOTO_OP(op_fail);  // new is subset of old, lp<begin
	 n = ds->begin - lp;
	 if(lp < ds->begin) ds->begin = lp;   // new left of old
      }else	// create span, happens once per DFA
	 addDotSpan(ms,dfa,lp); // to end of text is *mine*
   }
#else
   if(!(gid = dotsplat(ms,dfa,lp,&n))) GOTO_OP(op_fail);
   if(gid==1) sdf = NOTADUP;
#endif

      // find first start points
   for(startPts = c = 0; c < psz; c++)	// build sparse vector of start points
      if( (ptr = memrchr(lp, dspcs[c],n)) ) dsp_lps[startPts++] = ptr;
   if(!startPts) GOTO_OP(op_fail);

   gid = ++ms->gid;

   while(1){	// serialize and fork prefix points
      // find right most start point
#if 0
      for(ptr = 0, qtr = prefix_lps, i = 0; i < startPts; i++,qtr++)
	 if(*qtr && (!ptr || (*qtr > ptr))){ ptr = *qtr; c = i; }
      if(ptr) dsp_lps[c] = memrchr(lp, *ptr, ptr - (char *)lp);
      else break;	// found them all
#else
      for(ptr = *(pp = dsp_lps), qtr = &dsp_lps[1], i = startPts; 
	       --i; qtr++)
	 if(*qtr && *qtr > ptr) ptr = *(pp = qtr);
      if(ptr) *pp = memrchr(lp, *ptr, ptr - (char *)lp);
      else break;	// searched them all
#endif

      if(forkk(ms,dfa,(UChar *)ptr,bopat,stator,gid,serial, sdf)) break;
   }   
   GOTO_OP(op_fail);

#else // don't HAVE_MEMRCHR
   // fallback: skip DOTSTARz and do .* the slow and easy way
   dfa += *dfa + 2; GOTO_OP(op_DOTSTAR);
#endif  // HAVE_MEMRCHR
}

OP_SIG(op_OIE){ ms->oie = 1; JMP_NEXT_OP(); }

//////////////////////

_H_ static OpAddr re_ops[] = {
  op_END,
  op_CHR,    op_CHRi,    op_ANY,     op_SET,    op_NSET,		 //  1
  op_BOL,    op_EOL,     op_BOT,     op_EOT,				//  6
  op_BOW,    op_EOW,     op_REF,   				       // 10
  op_DIGIT,  op_N_DIGIT, op_SPACE,   op_N_SPACE,op_ALPHA, op_N_ALPHA, // 13
  op_CLO,    op_CLO,     op_CLOMN,   op_CLOMN,			     // 19
  op_AORB,   op_NODE,	 op_EDON,				    // 23
  op_STR,    op_HOLDS,   op_PACMAN,				   // 26
  op_DOTSTAR,op_DOTSTARb,op_DOTSTARz,op_OIE,			  // 29
};

#endif	// TAIL_CALL


   /* Walk the DFA ops looking for specified op.
    * Starts looking at dfa, does not single step first. Because some requre
    *   that (doNode).
    * inThisNode: 1: Only stop if stopAt is in Node dfa starts in. Unless
    *   try to leave that Node, in which case fail.
    * Does not look inside CLO or CLOMN.
    * Returns: *dfa == stopAt or 0
    */
static Byte *dfaScanForward(
     Byte *dfa, int stopAt, int inThisNode, Byte **_tailCLO){
#if 0
   int n, lvl = 0;

   while(*dfa != END){
      if(*dfa == stopAt && (lvl==0 || !inThisNode)) return dfa;

      DEBUGCODE( if(*dfa > LAST_OP) return 0; )	// range check

      switch(*dfa++){
	 case STR: dfa += (*dfa + 1); break;
	 case CLOMN:
	    dfa += 2;
	    //fallthrough
	 case CLO: case CLOP: case ONE:
	    n = 1;  // CYA
	    switch(*dfa){
	       case SPACE: case N_SPACE:	// eg CLO SPACE END
	       case DIGIT: case N_DIGIT:
	       case ALPHA: case N_ALPHA:
	       case ANY:            n = ANYSKIP;    break;
	       case CHR: case REF:  n = CHRSKIP;    break; // CLO CHR chr END
	       case SET: case NSET: n = SETSKIP;    break;
	       case BOT:	    n = dfa[2] + 3; break;
	       #if DFA_DEBUG
	       default: return 0;
	       #endif
	    }
	    dfa += n;	// remember dfa++
	    break;
	 case HOLDS:
	 case CHR: case BOT: case EOT: case REF:
	 case DOTSTARb:			dfa++;	       break;
         case AORB:			dfa += 2;      break;
         case SET:  case NSET:		dfa += BITBLK; break;

	 case NODE: lvl++; break;
	 case EDON: 
	    if(--lvl < 0 && inThisNode) return 0; // DFA fail
	    break;
      }// switch
   }// while

#else
   // Arggh! slower. At best, not faster
   #define M42	0x30	// magic number
   // size of op - 1
   // END      CHR     CHRi    ANY     SET     NSET    BOL EOL BOT EOT BOW EOW REF       DIGIT   N_DIGIT SPACE   N_SPACE ALPHA   N_ALPHA  CLO  CLOP ONE CLOMN AORB NODE EDON STR HOLDS PACMAN DOTSTAR DOTSTARb DOTSTARz OIE 
   static Byte opskp[] = {
      0,       1,      1,      0,      BITBLK, BITBLK, 0,  0,  1,  1,  0,  0,  1,        0,      0,      0,      0,      0,      0,       M42, M42, M42,M42,  2,   0,   0,   0,  1,    0,     0,      1,       0,       0, };
   static Byte skp2[]  = { // op == CLO/CLOP/ANY/CLOMN: size of CLO op
      ANYSKIP, CHRSKIP,CHRSKIP,ANYSKIP,SETSKIP,SETSKIP,0,  0,  M42,0,  0,  0,  CHRSKIP,  ANYSKIP,ANYSKIP,ANYSKIP,ANYSKIP,ANYSKIP,ANYSKIP, 0,   0,   0,  0,    0,   0,   0,   0,  0,    0,     0,      0,       0,       0, };

   int   n, lvl = 0, op;
   Byte *tailCLO = 0;	//!!!doc

   while(*dfa != END){
      if(*dfa == stopAt && (lvl==0 || !inThisNode)) return dfa;

      DEBUGCODE( if(*dfa > LAST_OP) return 0; )	// range check

      n = opskp[op = *dfa++];
      if(n==M42){	// a closure
	 tailCLO = dfa;
	 // CLO/CLOP/ONE  dfa  or  CLO       BOT flags sz dfa
	 // CLOMN m n     dfa  or  CLOMN m n BOT flags sz dfa
	 if(op==CLOMN) dfa += 2;
	 if( (n = skp2[*dfa]) == M42) dfa += dfa[2] + 3;	// (a*c)*
	 else			      dfa += n;
	 continue;
      }
      if(op!=EOT && op!=EDON) tailCLO = 0;
      switch(op){
	 default: dfa += n;	   break;
	 case STR:  dfa += (*dfa + 1); break;
	 case DOTSTARz: dfa += (*dfa + 2); break;
	 case NODE:     lvl++;		       break;
	 case EDON: 
	    if(--lvl < 0 && inThisNode) return 0; // DFA fail
	    break;
      }// switch
   }// while
#endif

   if(_tailCLO && tailCLO) *_tailCLO = tailCLO - 1;

   if(END==stopAt) return dfa;	// op_CLOMN(): dfaScanForward(END)
   return 0;	// not found
}

    // Returns: 0 (error), size
int dfaSz(Byte *dfa){
   Byte *end = dfa + 1;	// flags

   if(*end==PREFIX)	// dfaScanForward doesn't know PREFIX
      end += end[1] + PFXHEADERSZ;
   end = dfaScanForward(end,0,0,0);
   if(!end) return 0;
   return end - dfa + 1;
}

#if 1
/* regExpSubs: substitute the matched portions of the src in dst.
 *	&	substitute the entire matched pattern.
 *	\digit	substitute a subpattern, with the given
 *		tag number. Tags are numbered from 1 to
 *		9. If the particular tagged subpattern
 *		does not exist, null is substituted.
 * 	!!!Note: if the line that was used regExpMatch() has gone byebye
 *	  then \digit will blow cookies since the tags point into the line.
 * I *really* don't like this routine but I use it so ...
 * Input:
 *   src:
 *   dst:
 * Returns:
 *   1:  Everything went as expected
 *   0:  Bad src or no match.
 */
int regExpSubs(char *src, char *dst, char *tags[]){
   char   c, *bp, *ep;
   int	   pin;
   char **bopat = tags, **eopat = EOPAT(tags);

   if(!tags[0]) return 0;

   while((c = *src++)){
      switch(c){
	 case '&': pin = 0; break;
	 case '\\': 
	    c = *src++;
	    if(c >= '0' && c <= '9') { pin = c - '0'; break; }
	 default: *dst++ = c; continue;
      }
      if((bp = bopat[pin]) && (ep = eopat[pin])){
	 while(*bp && bp < ep) *dst++ = *bp++;
	 if(bp < ep) return 0;
      }
   }
   *dst = '\0';
   return 1;
}
#endif

/* ******************************************************************** */
/* ******************* DFA Pretty Printer  **************************** */
/* ******************************************************************** */

// I dump DFAs a LOT (in gdb) so a pretty printer is worth the effort

#ifdef _MSC_VER
   #define strcat(dst,src) strcat_s(dst,sizeof(tab),src)
#endif

#define PRINT(op)    printf("%4ld: %s%s",       dfa - addr0, tab,op)
#define PRINTLN(op)  PRINT(op); printf("\n");
#define PRINTLNc(op) printf("%4ld: %s%s %c\n", dfa - addr0, tab,op, *dfa); dfa++
#define PRINTn(op)   printf("%4ld: %s%s%d",    dfa - addr0, tab,op, *dfa); dfa++
#define PRINTLNn(op) PRINTn(op); printf("\n");

static Byte *_dfaDump(Byte *dfa, Byte *addr0, int indent){
   Byte *dp;
   int   n;

   char tab[400];
   #define TABSZ 1
   #define TAB   "."	// TABSZ
   *tab = '\0'; for(n = indent; 0 < n--; ) strcat(tab,TAB);

   #define INDENT indent++; strcat(tab,TAB);
   #define DEDENT if(indent > 0) tab[--indent*TABSZ] = '\0';

   while(*dfa != END)
      switch(*dfa++){
	 case ONE:   PRINT("ONE (?)");  goto clo;
	 case CLOP:  PRINT("CLOP (+)"); goto clo;
	 case CLOMN: printf("%4ld: %sCLOMN {%d,%d}",dfa - addr0, tab,*dfa,dfa[1]);
	    	     dfa += 2; goto clo;
	 case CLO:   PRINT("CLOSURE (*)");
	 clo:
	    switch(*dfa){
	       case CHR: case CHRi:     break;
	       case SPACE: case N_SPACE:
	       case DIGIT: case N_DIGIT:
	       case ALPHA: case N_ALPHA:
	       case ANY:		break;
	       case SET: case NSET:     break;
	       case BOT:
		  n = dfa[1];	// flags
		  printf(" : BOT : size: %d : flags: 0x%x: ",dfa[2],n);
		  if(n & CLO_PACMAN) printf("PACMAN ");
		  if(n & CLO_VWIDTH) printf("VWIDTH ");
		  printf((n & CLO_TAGS) ? "tags " : "cosmetic ");
		  dfa += 3;
		  break;
	       default:
		  printf("\nBad dfa. opcode %o\n", dfa[-1]);
		  return 0;
	    }
	    printf("\n");
	    if(!(dfa = _dfaDump(dfa,addr0,indent + 1))) return 0;
	    break;
	 case CHR:  PRINTLNc("CHR");	    break;
	 case CHRi: PRINTLNc("CHRi");	    break;
	 case STR:	// STR<byte><text>
	    PRINT("STR(");
	    n = *dfa++;		// size
	    #if ANDTHENULL
	       printf("%d)%s\n",n,(char *)dfa);
	    #else
	       printf("%d)",n);
	       for(int z = 0; z < n; z++) printf("%c",dfa[z]); printf("\n");
	    #endif
	    dfa += n;
	    break;
	 case ANY: PRINTLN("ANY (.)");      break;
	 case BOL: PRINTLN("BOL (^)");      break;
	 case EOL: PRINTLN("EOL ($)");      break;

	 case SPACE:   PRINTLN("SPACE (\\s)");  break;
	 case N_SPACE: PRINTLN("!SPACE (\\S)"); break;
	 case DIGIT:   PRINTLN("DIGIT (\\d)");  break;
	 case N_DIGIT: PRINTLN("!DIGIT (\\D)"); break;
	 case ALPHA:   PRINTLN("ALPHA (\\w)");  break;
	 case N_ALPHA: PRINTLN("!ALPHA (\\W)"); break;

	 case BOT: PRINTLNn("BOT "); INDENT;	break;
	 case EOT: DEDENT; PRINTLNn("EOT ");	break;
	 case BOW: PRINTLN("BOW (\\<)");	break;
	 case EOW: PRINTLN("EOW (\\>)");	break;
	 case AORB: 
	    if((n = dfa[1])){
	       PRINT("OR: ");
	       if(n==0xff) printf("Tag(%d). Many hops to sibling OR",dfa[0]);
	       else        printf("Tag(%d). %d hop(s) to sibling OR",dfa[0],n);
	       dp = dfaScanForward(dfa + 2, AORB, 1,0);
	       printf(" at %ld\n",dp - addr0 + 1);
	    }else{ PRINT("OR: "); printf("Tags(%d). Nil\n",dfa[0]); }
	    dfa += 2;
	    break;
	 case NODE: PRINTLN("Begin NODE"); INDENT; break;
	 case EDON: DEDENT; PRINTLN("End NODE");   break;
	 case REF:  PRINTLNn("REF \\");		   break;
	 case SET:
	    PRINT("SET [");
	    for(n = 0; n < MAXCHR; n++) if(ISINSET(dfa,n)) printf("%c",n);
	    printf("]\n");
	    dfa += BITBLK;
	    break;
	 case NSET:
	    PRINT("Not SET [^");
	    for(n = 0; n < MAXCHR; n++) if(ISINSET(dfa,n)) printf("%c",n);
	    printf("]\n");
	    dfa += BITBLK;
	    break;
	 case PACMAN:   PRINTLN("PACMAN");		      break;
	 case OIE:	PRINTLN("Check Point");		      break;
	 case DOTSTAR:  PRINTLN("DOTSTAR");		      break;
	 case DOTSTARb: PRINTLNc("DOTSTARb");		      break;
	 case DOTSTARz: 
	    n = *dfa + 1;
	    PRINTn("DOTSTARz "); printf(":%s\n",dfa);
	    dfa += n; 
	    break;
	 case HOLDS:    PRINTLNn("HOLDS: Top hops to STR: "); break;
	 case STAKE:    PRINTLN("STAKE");		      break;
	 case PREFIX:
	    PRINT("PREFIX: "); printf("%d %s\n",dfa[0],&dfa[1]);
	    dfa += dfa[0] + 2;
	    break;
	 default:
	    printf("Bad dfa. Opcode %d\n", dfa[-1]);
	    return 0;
     }// switch

    dfa++;
    PRINTLN("END");
    return dfa;
}

void dfaDump(Byte *dfa, int showSz){
   Byte *end, *addr0 = dfa;
   char *tab = "";

   PRINT("DFA flags: "); printf("%x\n",*dfa);
   end = _dfaDump(dfa + 1,dfa + 1,0);  // skip over OR hint
   if(end && showSz) printf("%ld bytes\n",end - dfa);
}


// (650) 253-0001. Russ Cox test squence:  (\d{3}-|\(\d{3}\)\s+)(\d{3}-\d{4})
// search this file(135,363 bytes): with PREFIX: 0.003635 sec, w/o: 0.068074
// 18x speed up --> 37mb/sec
