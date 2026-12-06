# =============================================================================
# Golden Tutorial — 02. 간단한 노드 활용 (RenNode Studio 자동 생성)
# =============================================================================

label chapter_tutorial_02:
    scene bg_washington with Dissolve(0.60)
    show ch_e sp_happy at rn_pos(xp=0.50, yp=1.00, sc=1.00, xf=1.0) with dissolve
    ch_e "02 과정에서는 노드를 엮어 짧은 장면을 만들어 볼게요. 각 노드가 어떻게 이어져 있는지 살펴보세요."
    $ v_player_name = renpy.input("당신의 이름은?", default="여행자", length=14).strip() or "여행자" # player_name
    # [이벤트] 첫 만남 기록
    $ v_met_eileen = True # met_eileen
    $ v_affection = 0 # affection
    ch_e "[v_player_name] 님, 오늘은 뭘 할까요?"
    menu:
        "같이 산책하자":
            # [이벤트] 호감도 +2
            $ v_affection += 2 # affection
            show ch_e at rn_anim_bounce(cnt=2, dur=0.20, amp=36)
            $ renpy.pause(0.80, hard=False)
            ch_e "좋아요! 같이 걸어요."
            jump _rn_t2_9
        "그냥 쉬자":
            # [이벤트] 호감도 +1
            $ v_affection += 1 # affection
            ch_e "그것도 좋죠. 잠깐 쉬어 가요."
            jump _rn_t2_9

label _rn_t2_9:
    if v_affection >= 2:
        $ renpy.notify("에일린의 호감도가 크게 올랐다!")
        show ch_e sp_vhappy at rn_pos(xp=0.50, yp=1.00, sc=1.00, xf=1.0) with dissolve
        ch_e "오늘 정말 즐거웠어요, [v_player_name] 님!"
        jump _rn_t2_c
    else:
        ch_e "다음에는 같이 산책해요."
        jump _rn_t2_c

label _rn_t2_c:
    show ch_e sp_happy at rn_pos(xp=0.50, yp=1.00, sc=1.00, xf=1.0) with dissolve
    ch_e "입력, 변수, 선택지, 조건을 이렇게 엮으면 플레이어마다 다른 장면이 돼요."
    ch_e "02 과정을 마쳤어요. 과정 선택 메뉴로 돌아갈게요."
    jump tutorial_menu
