1 ' DATE$ "MM-DD-YYYY" and TIME$ "HH:MM:SS" of the clock: their shape
10 D$ = DATE$: T$ = TIME$
20 PRINT LEN(D$); MID$(D$, 3, 1); MID$(D$, 6, 1); VAL(MID$(D$, 7)) > 2000
30 PRINT LEN(T$); MID$(T$, 3, 1); MID$(T$, 6, 1); VAL(T$) < 24
40 ON ERROR GOTO 100
50 DATE$
60 END
100 PRINT "error"; ERR; "in"; ERL: RESUME NEXT
