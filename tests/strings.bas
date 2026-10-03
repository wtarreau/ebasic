10 REM strings, functions and garbage collection
20 A$ = "Hello": B$ = A$ + ", " + "World": PRINT B$; LEN(B$)
30 PRINT LEFT$(B$, 5); "|"; RIGHT$(B$, 5); "|"; MID$(B$, 8); "|"; MID$(B$, 8, 3); "|"; MID$(B$, 50); "|"
40 PRINT INSTR(B$, "o"); INSTR(6, B$, "o"); INSTR(B$, "z"); INSTR(B$, ""); INSTR(3, "abc", "")
50 PRINT ASC("A"); CHR$(66); STR$(-5); STR$(5); "|"; HEX$(255); OCT$(64); SPACE$(2); "|"; STRING$(3, 42); STRING$(2, "ab")
60 PRINT VAL("12"); VAL(STR$(3.5)) * 2; LEN(""); "A" + ""; "" + "B"
70 C$ = A$: C$ = C$ + "!": PRINT A$; " "; C$
80 D$ = "ABCDEF": MID$(D$, 3) = "xy": PRINT D$: MID$(D$, 5, 1) = "ZZZ": PRINT D$
90 E$ = "lit": MID$(E$, 1, 1) = "b": PRINT E$
100 DIM S$(20)
110 FOR N = 1 TO 2000
120 S$(N MOD 20) = STRING$(N MOD 50, 65 + N MOD 26) + STR$(N)
130 T$ = T$ + "x": IF LEN(T$) > 200 THEN T$ = ""
140 NEXT
150 PRINT S$(0); "|"; S$(19); "|"; LEN(T$)
160 FOR N = 1 TO 20: IF S$(N MOD 20) <> STRING$((1980 + N) MOD 50, 65 + (1980 + N) MOD 26) + STR$(1980 + N) THEN PRINT "bad"; N
170 NEXT
180 PRINT "Z" > "A"; "a" > "B"; "AB" = "AB"; "ABC" > "AB"; "" < "A"
190 X$ = "a" + CHR$(34) + "b": PRINT X$; LEN(X$)
200 PRINT "tab:"; TAB(10); "x"; SPC(3); "y"
210 PRINT 1, "two", 3; "four"; 5
220 PRINT "no newline";
230 PRINT
240 U$ = STRING$(255, "u"): PRINT LEN(U$)
250 ON ERROR GOTO 300
260 U$ = U$ + "x"
270 END
300 PRINT "error"; ERR: RESUME 270
