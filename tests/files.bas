10 REM sequential files
20 OPEN "data.txt" FOR OUTPUT AS #1
30 PRINT #1, "line one"
40 PRINT #1, 1; 2; 3
50 WRITE #1, "a, b", 42, -1.5
60 CLOSE #1
70 OPEN "A", #2, "data.txt"
80 PRINT #2, "appended"
90 CLOSE
100 OPEN "data.txt" FOR INPUT AS 1
110 LINE INPUT #1, L$: PRINT "["; L$; "]"
120 INPUT #1, A, B, C: PRINT A + B + C
130 INPUT #1, S$, N, M: PRINT S$; "|"; N; M
140 WHILE NOT EOF(1): LINE INPUT #1, L$: PRINT "<"; L$; ">": WEND
150 PRINT LOF(1)
160 CLOSE 1
170 OPEN "I", 1, "data.txt": PRINT INPUT$(4, #1): CLOSE
180 NAME "data.txt" AS "renamed.txt"
190 FILES
200 KILL "renamed.txt"
210 FILES
220 ON ERROR GOTO 300
230 OPEN "missing" FOR INPUT AS #1
240 PRINT #3, "x"
250 OPEN "x" FOR OUTPUT AS #1: INPUT #1, A
260 OPEN "x" FOR OUTPUT AS #1
270 CLOSE: KILL "x": END
300 PRINT "error"; ERR; "in"; ERL: RESUME NEXT
