# =============================================================================
# RenNode Studio — 위치, 이동, 캐릭터 애니메이션 및 배경·카메라 트랜스폼
# =============================================================================

transform rn_pos(xp=0.5, yp=1.0, sc=1.0, xf=1.0):
    xalign xp
    yalign yp
    zoom sc
    xzoom xf
    yoffset 0
    xoffset 0
    alpha 1.0

transform rn_move_linear(xp=0.5, yp=1.0, sc=1.0, xf=1.0, dur=0.5):
    linear dur xalign xp yalign yp zoom sc xzoom xf

transform rn_move_ease(xp=0.5, yp=1.0, sc=1.0, xf=1.0, dur=0.5):
    ease dur xalign xp yalign yp zoom sc xzoom xf

transform rn_move_easein(xp=0.5, yp=1.0, sc=1.0, xf=1.0, dur=0.5):
    easein dur xalign xp yalign yp zoom sc xzoom xf

transform rn_move_easeout(xp=0.5, yp=1.0, sc=1.0, xf=1.0, dur=0.5):
    easeout dur xalign xp yalign yp zoom sc xzoom xf

transform rn_move_bounce(xp=0.5, yp=1.0, sc=1.0, xf=1.0, dur=0.5):
    easeout_bounce dur xalign xp yalign yp zoom sc xzoom xf

transform rn_anim_jump(cnt=2, dur=0.18, amp=45):
    block:
        easeout dur yoffset -amp
        easein dur yoffset 0
        repeat cnt

transform rn_anim_shake(cnt=3, dur=0.06, amp=16):
    block:
        linear dur xoffset -amp
        linear dur xoffset amp
        repeat cnt
    linear dur xoffset 0

transform rn_anim_nod(cnt=2, dur=0.16, amp=22):
    block:
        easein dur yoffset amp
        easeout dur yoffset 0
        repeat cnt

transform rn_anim_bounce(cnt=2, dur=0.2, amp=34):
    block:
        easeout dur yoffset -amp yzoom 1.04
        easein dur yoffset 4 yzoom 0.96
        ease 0.08 yoffset 0 yzoom 1.0
        repeat cnt

transform rn_anim_startle(cnt=1, dur=0.14, amp=24):
    block:
        easeout dur yoffset -amp zoom 1.06
        easein dur yoffset 0 zoom 1.0
        repeat cnt

transform rn_anim_sway(cnt=2, dur=0.28, amp=16):
    block:
        ease dur xoffset -amp
        ease dur xoffset amp
        repeat cnt
    ease dur xoffset 0

transform rn_anim_flash(cnt=3, dur=0.1, amp=0):
    block:
        linear dur alpha 0.25
        linear dur alpha 1.0
        repeat cnt

transform rn_bg_blur_in(dur=0.6):
    blur 24.0
    alpha 0.25
    parallel:
        ease dur blur 0.0
    parallel:
        linear dur alpha 1.0
