# =============================================================================
# 커버리지 — dir/Cov Chapter.RPY (RenNode Studio 자동 생성)
# =============================================================================

init python:
    x = 1

label chapter_cov_chapter:
    # 주석
    ## 둘째
    window show
    ch_e_nvl "{font=1@assets/fonts/asset_u1n0a9n5.ttf}줄1\n줄2 \n {w} \"따옴표\" \\ \n [v_1exgk6] [[없는변수] [] [[[이중]{/font}"
    window hide
    rn_nvl_narrator "raw \"x\""
    window auto
    ext "ext"
    ""
    # [이벤트] 이벤트
    $ v_1exgk6 += 1 # 호감도
    $ v_1exgk6 = v_1exgk6 / (0 if 0 != 0 else 1) # 호감도
    $ persistent.v_flag_x = True # flag x
    $ v_1wh5aa = 3 # 이름
    $ persistent.v_new_var -= 0 # new var
    stop music fadeout 1.5
    play music "assets/audio/asset_u13zzrbn.ogg" fadeout 0.5 fadein 2 volume 0.333 noloop # 교체: 브금
    play music "assets/audio/asset_u13zzrbn.ogg" # 브금
    # (BGM 에셋 미선택)
    play sound "assets/audio/asset_u13zzrbn.ogg" volume 0.7 loop # 효과음: 브금
    # (효과음 에셋 미선택)
    voice sustain
    stop voice
    voice "assets/audio/asset_u13zzrbn.ogg" # 보이스: 브금
    # (보이스 에셋 미선택)
    show ch_e sp_happy at rn_pos(xp=0.24, yp=1.00, sc=1.25, xf=-1.0) with dissolve
    show ch_e sp_happy at rn_pos(xp=0.13, yp=1.00, sc=1.00, xf=1.0) with fade
    show ch_e sp_happy
    show ch_e sp_happy at left
    show ch_e sp_happy at rn_pos(xp=NaN, yp=NaN, sc=1.00, xf=1.0)
    hide ext
    # (Ext 스프라이트 없음)
    # (캐릭터 미선택)
    show ch_e at rn_anim_shake(cnt=3, dur=0.14, amp=13)
    $ renpy.pause(0.84, hard=False)
    show ext at rn_anim_jump(cnt=1, dur=0.18, amp=36)
    $ renpy.pause(0.36, hard=False)
    # (애니메이션 대상 캐릭터 미선택)
    show ch_e at rn_move_bounce(xp=0.90, yp=1.00, sc=0.50, xf=1.0, dur=1.00)
    show ch_e at rn_move_ease(xp=0.33, yp=0.88, sc=1.00, xf=1.0, dur=0.50)
    scene bg_60rq36 with Dissolve(0.60)
    scene bg_60rq36 with Fade(0.0, 0.0, 0.60)
    scene bg_60rq36 with Fade(0.38, 0.1, 0.38)
    scene bg_60rq36 with Pixellate(0.60, 6)
    scene bg_60rq36 with CropMove(0.60, "wipeleft")
    scene bg_60rq36 with CropMove(0.60, "wiperight")
    scene bg_60rq36 with blinds
    scene expression Solid("#111827") at rn_bg_blur_in(dur=0.60)
    scene bg_60rq36
    scene expression Solid("#ff00aa") with Dissolve(0.60)
    with vpunch
    with hpunch
    with Fade(0.08, 0.05, 0.25, color="#ffffff")
    camera:
        subpixel True
        align (0.5, 0.5)
        ease 0.33 zoom 1.50
    camera:
        ease 0.50 zoom 1.0 align (0.5, 0.5)
    $ renpy.pause(1.00, hard=True)
    $ renpy.pause(2.35, hard=False)
    $ v_njwwr = renpy.input("이름을 입력하세요.", default="주인공", length=16).strip() or "주인공" # 플레이어 이름
    $ v_player_name = renpy.input("Name?", default="Kim \"K\"", length=8).strip() or "Kim \"K\"" # player_name
    $ renpy.notify("알림 \"!\"")
    $ renpy.notify("")
    $ renpy.movie_cutscene("assets/video/op.webm") # 영상
    # (비디오 에셋 미선택)
    nvl show
    nvl clear
    $ rn_active_ui = "preset_renpy_star" # UI 변경: 별빛 대화창 GUI (Tutorial 변형)
    $ rn_active_ui = "nope" # UI 변경: nope
    pass
    $ a = 1

        $ b = 2


    call tutorial_menu
    call lbl_87ocrd
    call lbl_start
    jump _rn_cov_61

label _rn_cov_61:
    menu:
        ch_e "  고르기  "
        "하나 [v_1exgk6]" if v_1exgk6 >= 3:
            if persistent.v_flag_x == False:
                jump _rn_cov_63
            else:
                return
        "선택지" if renpy.random.random() > 0.5:
            if True:
                return
            else:
                jump _rn_cov_63
        "셋":
            jump tut03_cheer
        "넷":
            "루프"
            jump _rn_cov_61

label _rn_cov_63:
    # [엔딩] 해피 엔딩
    return

label _rn_cov_67:
    menu:
        "계속하기":
            return

label _rn_cov_69:
    jump start
