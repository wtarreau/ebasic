10 REM full-screen clock: CLS, LOCATE, COLOR and INKEY$ (any key stops)
20 CLS: S = -1
30 T = INT(TIMER)
40 IF T = S THEN 90
50 S = T: H = INT(T / 3600) MOD 24: M = INT(T / 60) MOD 60: X = T MOD 60
60 LOCATE 10, 30: COLOR 14, 1
70 PRINT USING " Uptime ##:"; H;: PRINT RIGHT$(STR$(100 + M), 2); ":"; RIGHT$(STR$(100 + X), 2); " ";
80 COLOR 7, 0
90 IF INKEY$ = "" THEN 30
100 LOCATE 20, 1: PRINT "Bye."
