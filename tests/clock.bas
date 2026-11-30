1 ' DATE$ "MM-DD-YYYY" and TIME$ "HH:MM:SS" of the clock: their shape
10 D$ = DATE$: T$ = TIME$
20 PRINT LEN(D$); MID$(D$, 3, 1); MID$(D$, 6, 1); VAL(MID$(D$, 7)) > 2000
30 PRINT LEN(T$); MID$(T$, 3, 1); MID$(T$, 6, 1); VAL(T$) < 24
40 ON ERROR GOTO 200
50 DATE$
60 ' set: the time kept when the date changes, and the other way
70 DATE$ = "02-28-2030": TIME$ = "23:58"
80 PRINT DATE$; " "; LEFT$(TIME$, 5)
90 DATE$ = "2/29/24": PRINT DATE$; " "; LEFT$(TIME$, 5)
100 DATE$ = "12-31-99": TIME$ = "7": PRINT DATE$; " "; LEFT$(TIME$, 5)
110 TIME$ = "1:2:3": PRINT LEFT$(TIME$, 7)
120 ' wrong ones
130 DATE$ = "13-01-2030": DATE$ = "1-1": DATE$ = "1-1-2030x"
140 TIME$ = "24:00": TIME$ = "": TIME$ = "1:60"
150 DATE$ = 5
160 END
200 PRINT "error"; ERR; "in"; ERL: RESUME NEXT
