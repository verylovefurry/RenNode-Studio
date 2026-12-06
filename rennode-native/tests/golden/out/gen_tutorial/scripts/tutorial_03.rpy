# =============================================================================
# Golden Tutorial — 03. 심화 과정 (RenNode Studio 자동 생성)
# =============================================================================

label chapter_tutorial_03:
    scene bg_cave with Fade(0.40, 0.1, 0.40)
    show ch_e sp_happy at rn_pos(xp=0.50, yp=1.00, sc=1.00, xf=1.0) with dissolve
    ch_e "03 과정은 심화예요. 먼저 라벨과 점프로 정답을 맞힐 때까지 반복하는 퀴즈를 만들어요."
    # [이벤트] 시도 횟수 초기화
    $ v_tries = 0 # tries
    jump quiz_loop

label quiz_loop:
    # [섹션] 퀴즈 반복 지점
    menu:
        ch_e "렌파이에서 다른 라벨로 이동하는 명령은 무엇일까요?"
        "show":
            # [이벤트] 시도 +1
            $ v_tries += 1 # tries
            show ch_e sp_concerned at rn_pos(xp=0.50, yp=1.00, sc=1.00, xf=1.0) with dissolve
            ch_e "아쉬워요. 점프 노드로 퀴즈 처음으로 돌아갈게요."
            jump quiz_loop
        "jump":
            show ch_e sp_vhappy at rn_pos(xp=0.50, yp=1.00, sc=1.00, xf=1.0) with dissolve
            ch_e "정답이에요!"
            ch_e "코드 노드에서는 조건문 같은 Ren'Py 문법을 직접 쓸 수 있어요."
            if v_tries == 0:
                ch_e "한 번에 맞혔네요. 대단해요!"
            else:
                ch_e "[v_tries]번 틀렸지만 결국 맞혔어요."
            ch_e "선택지 항목에는 조건을 걸 수 있어요. 아래 첫 번째 선택지는 호감도가 1 이상일 때만 보여요."
            menu:
                ch_e "하나를 골라 주세요."
                "비밀 이야기 듣기" if v_affection >= 1:
                    ch_e "호감도를 올린 사람에게만 보이는 선택지였어요. 고마워요!"
                    jump _rn_t3_e
                "다음으로 넘어가기":
                    ch_e "좋아요, 다음으로 가요."
                    jump _rn_t3_e

label _rn_t3_e:
    ch_e "서브루틴은 여러 번 불러 쓸 수 있어요. 같은 응원 서브루틴을 두 번 호출할게요."
    call tut03_cheer
    call tut03_cheer
    ch_e "영구 변수는 게임을 다시 시작해도 남아요. 튜토리얼을 끝까지 본 횟수를 하나 올릴게요."
    # [이벤트] 완주 횟수 +1 (영구)
    $ persistent.v_tutorial_clears += 1 # tutorial_clears
    ch_e "지금까지 이 과정을 [persistent.v_tutorial_clears]번 끝까지 봤어요."
    ch_e "코드 닥터 버튼을 누르면 노드와 코드의 오타나 문법 실수를 찾아 줘요. 직접 만들 때 꼭 써 보세요."
    scene bg_washington with Dissolve(0.60)
    ch_e "모든 과정을 마쳤어요! 과정 선택 메뉴로 돌아갈게요."
    jump tutorial_menu

label tut03_cheer:
    # [섹션] 응원 서브루틴
    play sound "assets/audio/punch.opus" volume 0.7 # 효과음: punch
    show ch_e at rn_anim_jump(cnt=1, dur=0.18, amp=40)
    $ renpy.pause(0.36, hard=False)
    ch_e "힘내요!"
    # [엔딩] 서브루틴 끝 (return)
    return
