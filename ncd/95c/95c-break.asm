; OH pp. 161-162: PRGM inspects the instruction just executed after a
; keyboard stop. RUN resumes at its successor, even across a branch.
; 0x0a/0b are spare on the 95C (R.0-R.5 live at 0x33-38). Save both
; the PC/return stack and the partition descriptor before each fetch.
; 0x0e marks a keyboard stop. While marked, each PRGM/RUN transition
; exchanges the two positions. A key accepts the current position.
; fetch_save in bank 0 writes the checkpoint. B holds X throughout.
; P selects a keyboard stop (1), switch transition (2) or programmed halt (3).
break_state:
        if p # 1
          then go to br_switch
        0 -> c[w]
        c -> data address
        c + 1 -> c[x]
        c -> register 14
        return

br_switch:
        if p # 2
          then go to br_end
        0 -> c[w]
        c -> data address
        register -> c 14
        if c[w] = 0
          then go to br_done
        register -> c 10
        c -> a[w]
        p <- 1
        load constant 3
        load constant 0
        c -> data address
        register -> c 13
        a exchange c[w]
        c -> register 13
        0 -> c[w]
        c -> data address
        a exchange c[w]
        c -> register 10
        register -> c 11
        c -> a[w]
        p <- 1
        load constant 3
        load constant 0
        c -> data address
        register -> c 10
        a exchange c[w]
        c -> register 10
        0 -> c[w]
        c -> data address
        a exchange c[w]
        c -> register 11
br_done: return

break_clear:
        0 -> c[w]
        c -> data address
        c -> register 14
        return

; A queued stop can coincide with the final step or a programmed R/S.
; Consume it here too, before the idle keyboard decoder takes over.
br_end: if 0 = s 2
          then go to br_idle
        0 -> s 3
        pick key?
        if 0 = s 3
          then go to br_idle
        0 -> c[w]
        c - 1 -> c[w]
        c -> data address
        register -> c 15
        0 -> c[w]
        c -> data address
        c + 1 -> c[x]
        c -> register 14
br_idle: 0 -> s 2
        delayed rom @00
        go to L0063
