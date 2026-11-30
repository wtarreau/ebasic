1 ' ENVIRON$ reads the environment ("" when not set); malformed uses
10 ON ERROR GOTO 100
20 PRINT "["; ENVIRON$("EBASIC_NO_SUCH_VARIABLE"); "]"
30 PRINT ENVIRON$("")
40 ENVIRON "=value"
50 ENVIRON "NOEQUAL"
60 ENVIRON 5
70 END
100 PRINT "error"; ERR; "in"; ERL: RESUME NEXT
