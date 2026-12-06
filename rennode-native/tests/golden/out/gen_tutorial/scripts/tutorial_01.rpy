# =============================================================================
# Golden Tutorial — 01. 각 노드 설명 (RenNode Studio 자동 생성)
# =============================================================================

label chapter_tutorial_01:
    ch_e "01 과정에서는 노드를 하나씩 소개할게요. 지금 보이는 대사가 바로 텍스트 노드예요."
    ch_e "{b}굵게{/b}, {color=#ff5c77}색깔{/color}, {size=+8}크기{/size}처럼 글자 효과도 넣을 수 있어요. 대사 입력칸에서 @를 눌러 보세요."
    ch_e "NVL 모드 제어 노드는 화면 전체에 소설처럼 글을 쌓는 방식을 켜고 끄고 비워요."
    nvl show
    rn_nvl_narrator "이렇게 화면 전체에 글이 한 줄씩 쌓여요."
    rn_nvl_narrator "긴 독백이나 편지를 보여 줄 때 좋아요."
    nvl clear
    nvl hide
    ch_e "선택지 노드는 플레이어가 고른 답에 따라 이야기를 나눠요."
    menu:
        ch_e "산과 바다 중 어디가 좋아요?"
        "산":
            ch_e "산을 골랐군요. 갈래마다 다른 노드를 이어 붙이면 돼요."
            jump _rn_t1_c
        "바다":
            ch_e "바다를 골랐군요. 갈래마다 다른 노드를 이어 붙이면 돼요."
            jump _rn_t1_c

label _rn_t1_c:
    ch_e "텍스트 입력 노드는 플레이어가 쓴 글을 변수에 저장해요."
    $ v_player_name = renpy.input("이름을 알려 주세요.", default="여행자", length=14).strip() or "여행자" # player_name
    ch_e "반가워요, [v_player_name] 님! 대사에 [[변수 이름]을 쓰면 저장한 값이 들어가요."
    ch_e "이벤트 노드는 변수 값을 바꿔요. 지금 호감도(affection)를 1 올릴게요."
    # [이벤트] 호감도 +1
    $ v_affection += 1 # affection
    ch_e "IF 조건 노드는 변수 값에 따라 길을 나눠요."
    if v_affection >= 1:
        ch_e "호감도가 1 이상이라 이 대사가 나왔어요."
        jump _rn_t1_l
    else:
        ch_e "호감도가 아직 0이라 이 대사가 나왔어요."
        jump _rn_t1_l

label _rn_t1_l:
    ch_e "BGM 노드는 배경음악을 시작·교체·중지해요. 음악을 바꿔 볼게요."
    play music "assets/audio/renpyallstars.ogg" fadeout 1 fadein 1 volume 0.7 # 교체: Ren'Py All Stars
    ch_e "효과음 노드는 배경음악을 그대로 둔 채 소리를 한 번 재생해요."
    play sound "assets/audio/punch.opus" volume 0.9 # 효과음: punch
    ch_e "보이스 노드는 캐릭터 음성 채널로 재생하고, 다음 대사로 넘어가면 멈춰요. 여기서는 시계 소리로 대신할게요."
    voice "assets/audio/tower_clock.ogg" # 보이스: tower clock
    ch_e "들렸나요? 이 대사를 넘기면 보이스가 멈춰요."
    ch_e "캐릭터 노드는 캐릭터를 등장시키거나 퇴장시켜요. 친구를 불러 볼게요."
    show ch_e at rn_move_ease(xp=0.24, yp=1.00, sc=1.00, xf=1.0, dur=0.50)
    show ch_l sp_happy at rn_pos(xp=0.76, yp=1.00, sc=1.00, xf=1.0) with dissolve
    ch_l "안녕! 나는 루시야. 캐릭터 노드로 등장했어."
    ch_e "캐릭터 애니메이션 노드는 점프나 흔들기 같은 움직임을 반복해요."
    show ch_l at rn_anim_jump(cnt=2, dur=0.18, amp=44)
    $ renpy.pause(0.72, hard=False)
    ch_e "캐릭터 이동 노드는 위치를 부드럽게 옮겨요. 방금 제가 왼쪽으로 옮겨 간 것도 이 노드예요."
    hide ch_l with dissolve
    show ch_e at rn_move_ease(xp=0.50, yp=1.00, sc=1.00, xf=1.0, dur=0.50)
    ch_e "배경 노드는 배경을 바꾸고 전환 효과를 줘요."
    scene bg_whitehouse with Fade(0.40, 0.1, 0.40)
    ch_e "화면 연출 노드는 화면을 흔들거나 번쩍이게 해요."
    with vpunch
    ch_e "대기 노드는 정한 시간만큼 멈춰요. 1초 기다릴게요."
    $ renpy.pause(1.00, hard=False)
    ch_e "알림 팝업 노드는 화면 위쪽에 짧은 메시지를 띄워요."
    $ renpy.notify("알림 팝업 예시예요!")
    ch_e "비디오 컷신 노드는 webm 영상을 재생해요. 클릭하면 건너뛸 수 있어요."
    $ renpy.movie_cutscene("assets/video/oa4_launch.webm") # oa4_launch
    ch_e "UI 변경 노드는 GUI 프리셋을 바꿔요. 별빛 대화창으로 바꿔 볼게요."
    $ rn_active_ui = "preset_renpy_star" # UI 변경: 별빛 대화창 GUI (Tutorial 변형)
    ch_e "대화창 모양이 바뀌었죠? 원래대로 돌려 놓을게요."
    $ rn_active_ui = "preset_renpy_default" # UI 변경: Ren'Py 기본 GUI (Tutorial)
    ch_e "라벨 노드는 이름을 붙인 지점이고, 점프 노드는 그 라벨로 바로 이동해요."
    jump tut01_after_jump

label tut01_after_jump:
    # [섹션] 점프 도착 지점
    ch_e "점프 노드로 이 라벨까지 건너왔어요."
    ch_e "서브루틴 호출 노드는 라벨을 실행한 뒤 원래 자리로 돌아와요."
    call tut01_wave
    ch_e "서브루틴에서 돌아왔어요!"
    ch_e "코드 노드는 Ren'Py 코드를 그대로 실행해요. 노드로 없는 기능도 쓸 수 있어요."
    $ renpy.notify("코드 노드가 실행됐어요")
    ch_e "메모 노드는 작업용 메모라서 게임에는 나오지 않아요. 노드 에디터에서 이 근처의 메모를 찾아보세요."
    ch_e "스크립트 전환 노드는 다른 챕터의 시작 지점으로 이동하고, 종료 노드는 게임을 끝내거나 서브루틴에서 돌아가요."
    scene bg_washington with Dissolve(0.60)
    ch_e "01 과정을 마쳤어요. 과정 선택 메뉴로 돌아갈게요."
    jump tutorial_menu

label tut01_wave:
    # [섹션] 손 흔들기 서브루틴
    show ch_e at rn_anim_sway(cnt=2, dur=0.25, amp=30)
    $ renpy.pause(1.00, hard=False)
    ch_e "(서브루틴 안에서 손을 흔드는 중이에요.)"
    # [엔딩] 서브루틴 끝 (return)
    return
