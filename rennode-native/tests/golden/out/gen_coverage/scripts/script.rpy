# =============================================================================
# 커버리지 — 메인 스크립트 (RenNode Studio 자동 생성)
# =============================================================================

# 이벤트 변수 기본값
default v_affection = 0 # affection
default v_met_eileen = False # met_eileen
default v_tries = 0 # tries
default v_player_name = "여행자" # player_name
default persistent.v_tutorial_clears = 0 # tutorial_clears
default v_1exgk6 = 2.5 # 호감도
default persistent.v_flag_x = True # flag x
default v_1wh5aa = "A\"B\\C" # 이름
default v_3d = 0 # 3d
default persistent.v_new_var = 0 # new var
default v_njwwr = "" # 플레이어 이름

label start:
    # [섹션] 게임 시작
    scene bg_washington with Dissolve(0.80)
    play music "assets/audio/sunflower-slow-drag.ogg" fadein 1 volume 0.7 # Sunflower Slow Drag
    show ch_e sp_vhappy at rn_pos(xp=0.50, yp=1.00, sc=1.00, xf=1.0) with dissolve
    ch_e "렌노드 스튜디오에 오신 걸 환영해요! 저는 안내를 맡은 에일린이에요."
    ch_e "이 튜토리얼은 전부 노드로 만들어져 있어요. 노드 에디터에서 노드를 하나씩 눌러 보면 어떻게 만들었는지 볼 수 있어요."
    jump tutorial_menu

label tutorial_menu:
    # [섹션] 과정 선택 메뉴
    show ch_e sp_happy at rn_pos(xp=0.50, yp=1.00, sc=1.00, xf=1.0) with dissolve
    menu:
        ch_e "어떤 과정을 볼까요?"
        "01. 각 노드 설명":
            jump chapter_tutorial_01
        "02. 간단한 노드 활용":
            jump chapter_tutorial_02
        "03. 심화 과정":
            jump chapter_tutorial_03
        "튜토리얼 끝내기":
            show ch_e sp_vhappy at rn_pos(xp=0.50, yp=1.00, sc=1.00, xf=1.0) with dissolve
            ch_e "수고하셨어요. 이제 직접 노드를 이어 붙여 나만의 이야기를 만들어 보세요!"
            # [엔딩] 튜토리얼 끝
            return
