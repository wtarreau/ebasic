10 REM port extensions of the Unix port
20 PIN 3, 1: PIN 4, 0
30 PRINT PIN(3); PIN(4); PIN (3) + 1
40 T = MILLIS: PRINT T >= 0
50 PINS = 5: PRINT PINS
60 ON ERROR GOTO 100
70 PIN 40, 1
80 X = PIN
82 PRINT SHELL$("echo a; echo b"); "|"
84 PRINT SHELL("exit 3"); SHELL("true")
86 SHELL "echo direct"
90 END
100 PRINT "error"; ERR; "in"; ERL: RESUME NEXT
