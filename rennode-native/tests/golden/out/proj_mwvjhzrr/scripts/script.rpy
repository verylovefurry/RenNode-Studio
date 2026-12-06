# =============================================================================
# 새 미연시 프로젝트 — 메인 스크립트 (RenNode Studio 자동 생성)
# =============================================================================

# 이벤트 변수 기본값
default v_1 = False # 루프 1회차
default v_pnuc6n = 0 # 에일린 호감도
default v_gpmhak = 1 # 루프 횟수
default v_njwwr = "여행자" # 플레이어 이름

label start:
    # [섹션] 루프 시작점
    scene bg_1sqr5y with Fade(0.0, 0.0, 0.70)
    play music "assets/audio/renpyallstars.ogg" fadein 0.8 volume 0.75 # RenPy All-Stars (기본 BGM)
    if v_1 == True:
        $ rn_active_ui = "preset_renpy_star" # UI 변경: 별빛 대화창 GUI (Tutorial 변형)
        $ renpy.notify("루프 기억이 해금되었습니다! 별빛 GUI가 적용됩니다.")
        show ch_eileen sp_1ee9gf at rn_pos(xp=0.50, yp=1.00, sc=1.00, xf=1.0) with dissolve
        ch_eileen "{b}잠깐...{/b}{w} 너 [v_gpmhak]회차의 기억을 그대로 가지고 돌아온 거야?!"
        jump _rn_n_choice1
    else:
        show ch_eileen sp_mkckvm at rn_pos(xp=0.50, yp=1.00, sc=1.00, xf=1.0) with dissolve
        ch_eileen "안녕! 공식 Ren'Py GUI와 에셋으로 만든 데모에 온 걸 환영해.\n지금은 {color=#fbbf24}[v_gpmhak]회차{/color}야!"
        jump _rn_n_choice1

label _rn_n_choice1:
    menu:
        "에일린에게 어떤 반응을 보일까?"
        "반갑게 인사한다 (호감도 +10)":
            # [이벤트] 호감도 상승
            $ v_pnuc6n += 10 # 에일린 호감도
            ch_eileen "고마워! 현재 호감도는 {color=#86efac}[v_pnuc6n]{/color}점이야."
            jump _rn_n_bg_wh
        "깜짝 놀라게 장난을 친다 (효과음 + 흔들림)":
            play sound "assets/audio/punch.opus" volume 0.9 # 효과음: 충격 효과음 (Punch)
            with vpunch
            show ch_eileen at rn_anim_jump(cnt=2, dur=0.18, amp=46)
            $ renpy.pause(0.72, hard=False)
            ch_eileen "{size=+8}깜짝이야!!{/size}\nBGM은 끊기지 않고 효과음과 화면 진동이 같이 나왔지?"
            jump _rn_n_bg_wh
        "[[루프 비밀] 비밀 동굴로 함께 이동한다" if v_1 == True:
            scene bg_r5macm at rn_bg_blur_in(dur=0.90)
            show ch_eileen at rn_move_ease(xp=0.24, yp=1.00, sc=1.00, xf=1.0, dur=0.50)
            show ch_lucy sp_mkckvm at rn_pos(xp=0.76, yp=1.00, sc=1.00, xf=1.0) with dissolve
            ch_lucy "루프의 비밀을 풀었구나! 이제 진엔딩에 도달했어."
            # [엔딩] True Ending — 루프 해방
            return

label _rn_n_bg_wh:
    scene bg_75tx8p with Pixellate(0.80, 6)
    # [이벤트] 1회차 루프 기록
    $ v_1 = True # 루프 1회차
    $ v_gpmhak += 1 # 루프 횟수
    "시간이 거꾸로 감기며 처음 장소로 되돌아간다..."
    jump start

label _rn_n_dialogue_jo4cf:
    ch_eileen "안녕! 공식 Ren'Py GUI와 에셋으로 만든 데모에 온 걸 환영해.\n지금은 {color=#fbbf24}[v_gpmhak]회차{/color}야!"
    return
