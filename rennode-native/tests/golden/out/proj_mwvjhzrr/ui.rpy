# =============================================================================
# RenNode Studio — GUI 프리셋 화면 (타이틀 / 대화 / 퀵 메뉴 / 기록·저장·불러오기·설정)
# init offset 1: 기본 screens.rpy보다 나중에 정의되어 화면을 덮어씁니다.
# =============================================================================

init offset = 1

default rn_active_ui = "preset_renpy_star"
define config.main_menu_music = "assets/audio/renpyallstars.ogg"

# 한글 등 CJK 문구가 있는데 UI 폰트를 지정하지 않았을 때, 한글이 없는 DejaVuSans 대신 SDK 한글 폰트를 씁니다.
init -1 python:
    if renpy.loadable("fonts/SourceHanSansLite.ttf"):
        for _rn_b in (False, True):
            for _rn_i in (False, True):
                config.font_replacement_map["DejaVuSans.ttf", _rn_b, _rn_i] = ("fonts/SourceHanSansLite.ttf", _rn_b, _rn_i)

init -1 python:
    RN_UI_DEFAULT = "preset_renpy_star"
    RN_UI_PRESETS = {
    "preset_renpy_default": {
        "name": "Ren'Py 기본 GUI (Tutorial)",
        "textbox": "assets/gui/textbox.png",
        "namebox": "assets/gui/namebox.png",
        "choice_idle": "assets/gui/button/choice_idle_background.png",
        "choice_hover": "assets/gui/button/choice_hover_background.png",
        "dialogue_color": "#ffffff",
        "name_color": "#99ccff",
        "choice_color": "#cccccc",
        "choice_hover_color": "#ffffff",
        "dialogue_size": 22,
        "name_size": 30,
        "choice_size": 22,
        "show_quick_menu": True,
        "textbox_pos": (0, 535),
        "textbox_size": (1280, 185),
        "namebox_pos": (205, 508),
        "dialogue_pos": (269, 583),
        "dialogue_width": 742,
        "choice_pos": (640, 302),
        "choice_width": 794,
        "layers": [],
        "quick": [{"id": "q_rollback", "label": "되감기", "visible": True, "pos": (444, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "q_history", "label": "기록", "visible": True, "pos": (508, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "q_skip", "label": "스킵", "visible": True, "pos": (558, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "q_auto", "label": "자동", "visible": True, "pos": (608, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "q_save", "label": "저장", "visible": True, "pos": (658, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "q_load", "label": "불러오기", "visible": False, "pos": (708, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "q_prefs", "label": "설정", "visible": True, "pos": (786, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}],
        "quick_style": {"color": "#aaaaaa", "hover": "#ffffff", "size": 14, "font": gui.interface_text_font},
        "title": {
            "bg": "assets/gui/main_menu.jpg",
            "overlay": "assets/gui/overlay/main_menu.png",
            "logo": None,
            "logo_pos": (794, 144),
            "logo_size": (384, 144),
            "show_text": True,
            "text": "새 미연시 프로젝트",
            "text_pos": (768, 475),
            "text_color": "#ffffff",
            "text_size": 52,
            "subtitle": "Ren'Py 8.6 비주얼 노벨",
            "subtitle_pos": (768, 547),
            "subtitle_size": 22,
            "show_version": True,
            "version_pos": (768, 583),
            "font": gui.interface_text_font,
            "subtitle_font": gui.interface_text_font,
            "buttons": [{"id": "start", "label": "시작하기", "visible": True, "pos": (77, 288), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "load", "label": "불러오기", "visible": True, "pos": (77, 326), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "preferences", "label": "환경설정", "visible": True, "pos": (77, 365), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "about", "label": "정보", "visible": True, "pos": (77, 403), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "help", "label": "도움말", "visible": True, "pos": (77, 441), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "quit", "label": "종료", "visible": True, "pos": (77, 480), "size": (128, 36), "idle": None, "hover": None, "font": None}],
            "style": {"color": "#cbd5e1", "hover": "#ffffff", "size": 24, "font": gui.interface_text_font},
            "layers": [],
        },
        "menus": {
            "history": {
                "bg": "assets/gui/main_menu.jpg",
                "overlay": "assets/gui/overlay/game_menu.png",
                "show_title": True,
                "title": "기록",
                "title_pos": (51, 29),
                "title_color": "#99ccff",
                "title_size": 32,
                "title_font": gui.interface_text_font,
                "content_pos": (346, 72),
                "content_size": (896, 598),
                "buttons": [{"id": "nav_history", "label": "기록", "visible": True, "pos": (51, 216), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_save", "label": "저장", "visible": True, "pos": (51, 252), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_load", "label": "불러오기", "visible": True, "pos": (51, 288), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_prefs", "label": "설정", "visible": True, "pos": (51, 324), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_main", "label": "타이틀로", "visible": True, "pos": (51, 360), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_about", "label": "정보", "visible": True, "pos": (51, 396), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_help", "label": "도움말", "visible": True, "pos": (51, 432), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_quit", "label": "종료", "visible": True, "pos": (51, 468), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_return", "label": "돌아가기", "visible": True, "pos": (51, 648), "size": (128, 36), "idle": None, "hover": None, "font": None}],
                "style": {"color": "#888888", "hover": "#ffffff", "size": 22, "font": gui.interface_text_font},
                "layers": [],
                "mode": "menu",
                "panel_pos": (154, 58),
                "panel_size": (973, 576),
                "panel_color": "#000000b3",
                "panel_image": None,
                "slots": None,
            },
            "save": {
                "bg": "assets/gui/main_menu.jpg",
                "overlay": "assets/gui/overlay/game_menu.png",
                "show_title": True,
                "title": "저장",
                "title_pos": (51, 29),
                "title_color": "#99ccff",
                "title_size": 32,
                "title_font": gui.interface_text_font,
                "content_pos": (346, 72),
                "content_size": (896, 598),
                "buttons": [{"id": "nav_history", "label": "기록", "visible": True, "pos": (51, 216), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_save", "label": "저장", "visible": True, "pos": (51, 252), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_load", "label": "불러오기", "visible": True, "pos": (51, 288), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_prefs", "label": "설정", "visible": True, "pos": (51, 324), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_main", "label": "타이틀로", "visible": True, "pos": (51, 360), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_about", "label": "정보", "visible": True, "pos": (51, 396), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_help", "label": "도움말", "visible": True, "pos": (51, 432), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_quit", "label": "종료", "visible": True, "pos": (51, 468), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_return", "label": "돌아가기", "visible": True, "pos": (51, 648), "size": (128, 36), "idle": None, "hover": None, "font": None}],
                "style": {"color": "#888888", "hover": "#ffffff", "size": 22, "font": gui.interface_text_font},
                "layers": [],
                "mode": "menu",
                "panel_pos": (154, 58),
                "panel_size": (973, 576),
                "panel_color": "#000000b3",
                "panel_image": None,
                "slots": {"layout": "grid3x2", "cols": 3, "rows": 2, "count": 6, "slot_size": (275, 198), "spacing": 18, "idle": "assets/gui/button/slot_idle_background.png", "hover": "assets/gui/button/slot_hover_background.png", "thumb_pos": (14, 12), "thumb_size": (248, 135), "time_pos": (14, 154), "name_pos": (14, 176), "text_color": "#cccccc", "text_size": 14, "show_name": True},
            },
            "load": {
                "bg": "assets/gui/main_menu.jpg",
                "overlay": "assets/gui/overlay/game_menu.png",
                "show_title": True,
                "title": "불러오기",
                "title_pos": (51, 29),
                "title_color": "#99ccff",
                "title_size": 32,
                "title_font": gui.interface_text_font,
                "content_pos": (346, 72),
                "content_size": (896, 598),
                "buttons": [{"id": "nav_history", "label": "기록", "visible": True, "pos": (51, 216), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_save", "label": "저장", "visible": True, "pos": (51, 252), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_load", "label": "불러오기", "visible": True, "pos": (51, 288), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_prefs", "label": "설정", "visible": True, "pos": (51, 324), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_main", "label": "타이틀로", "visible": True, "pos": (51, 360), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_about", "label": "정보", "visible": True, "pos": (51, 396), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_help", "label": "도움말", "visible": True, "pos": (51, 432), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_quit", "label": "종료", "visible": True, "pos": (51, 468), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_return", "label": "돌아가기", "visible": True, "pos": (51, 648), "size": (128, 36), "idle": None, "hover": None, "font": None}],
                "style": {"color": "#888888", "hover": "#ffffff", "size": 22, "font": gui.interface_text_font},
                "layers": [],
                "mode": "menu",
                "panel_pos": (154, 58),
                "panel_size": (973, 576),
                "panel_color": "#000000b3",
                "panel_image": None,
                "slots": {"layout": "grid3x2", "cols": 3, "rows": 2, "count": 6, "slot_size": (275, 198), "spacing": 18, "idle": "assets/gui/button/slot_idle_background.png", "hover": "assets/gui/button/slot_hover_background.png", "thumb_pos": (14, 12), "thumb_size": (248, 135), "time_pos": (14, 154), "name_pos": (14, 176), "text_color": "#cccccc", "text_size": 14, "show_name": True},
            },
            "preferences": {
                "bg": "assets/gui/main_menu.jpg",
                "overlay": "assets/gui/overlay/game_menu.png",
                "show_title": True,
                "title": "설정",
                "title_pos": (51, 29),
                "title_color": "#99ccff",
                "title_size": 32,
                "title_font": gui.interface_text_font,
                "content_pos": (346, 72),
                "content_size": (896, 598),
                "buttons": [{"id": "nav_history", "label": "기록", "visible": True, "pos": (51, 216), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_save", "label": "저장", "visible": True, "pos": (51, 252), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_load", "label": "불러오기", "visible": True, "pos": (51, 288), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_prefs", "label": "설정", "visible": True, "pos": (51, 324), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_main", "label": "타이틀로", "visible": True, "pos": (51, 360), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_about", "label": "정보", "visible": True, "pos": (51, 396), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_help", "label": "도움말", "visible": True, "pos": (51, 432), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_quit", "label": "종료", "visible": True, "pos": (51, 468), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_return", "label": "돌아가기", "visible": True, "pos": (51, 648), "size": (128, 36), "idle": None, "hover": None, "font": None}],
                "style": {"color": "#888888", "hover": "#ffffff", "size": 22, "font": gui.interface_text_font},
                "layers": [],
                "mode": "menu",
                "panel_pos": (154, 58),
                "panel_size": (973, 576),
                "panel_color": "#000000b3",
                "panel_image": None,
                "slots": None,
            },
        },
        "plugin_layers": {},
    },
    "preset_renpy_star": {
        "name": "별빛 대화창 GUI (Tutorial 변형)",
        "textbox": "assets/gui/startextbox.png",
        "namebox": "assets/gui/namebox.png",
        "choice_idle": "assets/gui/button/choice_idle_background.png",
        "choice_hover": "assets/gui/button/choice_hover_background.png",
        "dialogue_color": "#fef3c7",
        "name_color": "#fcd34d",
        "choice_color": "#e2e8f0",
        "choice_hover_color": "#fde68a",
        "dialogue_size": 23,
        "name_size": 30,
        "choice_size": 22,
        "show_quick_menu": True,
        "textbox_pos": (0, 535),
        "textbox_size": (1280, 185),
        "namebox_pos": (205, 508),
        "dialogue_pos": (269, 583),
        "dialogue_width": 742,
        "choice_pos": (640, 302),
        "choice_width": 794,
        "layers": [{"kind": "image", "pos": (24, 29), "size": (200, 200), "img": "assets/gui/sample-animated-200x200_mwwnjn0j.webp"}, {"kind": "image", "pos": (246, 28), "size": (220, 211), "img": "assets/gui/cat-cat-dance_mwwnjtge.gif"}],
        "quick": [{"id": "q_rollback", "label": "되감기", "visible": True, "pos": (444, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "q_history", "label": "기록", "visible": True, "pos": (508, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "q_skip", "label": "스킵", "visible": True, "pos": (558, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "q_auto", "label": "자동", "visible": True, "pos": (608, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "q_save", "label": "저장", "visible": True, "pos": (658, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "q_load", "label": "불러오기", "visible": False, "pos": (708, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "q_prefs", "label": "설정", "visible": True, "pos": (786, 695), "size": (128, 36), "idle": None, "hover": None, "font": None}],
        "quick_style": {"color": "#aaaaaa", "hover": "#ffffff", "size": 14, "font": gui.interface_text_font},
        "title": {
            "bg": "assets/gui/main_menu.jpg",
            "overlay": "assets/gui/overlay/main_menu.png",
            "logo": None,
            "logo_pos": (794, 144),
            "logo_size": (384, 144),
            "show_text": True,
            "text": "새 미연시 프로젝트",
            "text_pos": (768, 475),
            "text_color": "#ffffff",
            "text_size": 52,
            "subtitle": "Ren'Py 8.6 비주얼 노벨",
            "subtitle_pos": (768, 547),
            "subtitle_size": 22,
            "show_version": True,
            "version_pos": (768, 583),
            "font": gui.interface_text_font,
            "subtitle_font": gui.interface_text_font,
            "buttons": [{"id": "start", "label": "시작하기", "visible": True, "pos": (77, 288), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "load", "label": "불러오기", "visible": True, "pos": (77, 326), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "preferences", "label": "환경설정", "visible": True, "pos": (77, 365), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "about", "label": "정보", "visible": True, "pos": (77, 403), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "help", "label": "도움말", "visible": True, "pos": (77, 441), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "quit", "label": "종료", "visible": True, "pos": (77, 480), "size": (128, 36), "idle": None, "hover": None, "font": None}],
            "style": {"color": "#cbd5e1", "hover": "#ffffff", "size": 24, "font": gui.interface_text_font},
            "layers": [],
        },
        "menus": {
            "history": {
                "bg": "assets/gui/main_menu.jpg",
                "overlay": "assets/gui/overlay/game_menu.png",
                "show_title": True,
                "title": "기록",
                "title_pos": (51, 29),
                "title_color": "#99ccff",
                "title_size": 32,
                "title_font": gui.interface_text_font,
                "content_pos": (346, 72),
                "content_size": (896, 598),
                "buttons": [{"id": "nav_history", "label": "기록", "visible": True, "pos": (51, 216), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_save", "label": "저장", "visible": True, "pos": (51, 252), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_load", "label": "불러오기", "visible": True, "pos": (51, 288), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_prefs", "label": "설정", "visible": True, "pos": (51, 324), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_main", "label": "타이틀로", "visible": True, "pos": (51, 360), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_about", "label": "정보", "visible": True, "pos": (51, 396), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_help", "label": "도움말", "visible": True, "pos": (51, 432), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_quit", "label": "종료", "visible": True, "pos": (51, 468), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_return", "label": "돌아가기", "visible": True, "pos": (51, 648), "size": (128, 36), "idle": None, "hover": None, "font": None}],
                "style": {"color": "#888888", "hover": "#ffffff", "size": 22, "font": gui.interface_text_font},
                "layers": [],
                "mode": "menu",
                "panel_pos": (154, 58),
                "panel_size": (973, 576),
                "panel_color": "#000000b3",
                "panel_image": None,
                "slots": None,
            },
            "save": {
                "bg": "assets/gui/main_menu.jpg",
                "overlay": "assets/gui/overlay/game_menu.png",
                "show_title": True,
                "title": "저장",
                "title_pos": (51, 29),
                "title_color": "#99ccff",
                "title_size": 32,
                "title_font": gui.interface_text_font,
                "content_pos": (346, 72),
                "content_size": (896, 598),
                "buttons": [{"id": "nav_history", "label": "기록", "visible": True, "pos": (51, 216), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_save", "label": "저장", "visible": True, "pos": (51, 252), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_load", "label": "불러오기", "visible": True, "pos": (51, 288), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_prefs", "label": "설정", "visible": True, "pos": (51, 324), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_main", "label": "타이틀로", "visible": True, "pos": (51, 360), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_about", "label": "정보", "visible": True, "pos": (51, 396), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_help", "label": "도움말", "visible": True, "pos": (51, 432), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_quit", "label": "종료", "visible": True, "pos": (51, 468), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_return", "label": "돌아가기", "visible": True, "pos": (51, 648), "size": (128, 36), "idle": None, "hover": None, "font": None}],
                "style": {"color": "#888888", "hover": "#ffffff", "size": 22, "font": gui.interface_text_font},
                "layers": [],
                "mode": "menu",
                "panel_pos": (154, 58),
                "panel_size": (973, 576),
                "panel_color": "#000000b3",
                "panel_image": None,
                "slots": {"layout": "grid3x2", "cols": 3, "rows": 2, "count": 6, "slot_size": (275, 198), "spacing": 18, "idle": "assets/gui/button/slot_idle_background.png", "hover": "assets/gui/button/slot_hover_background.png", "thumb_pos": (14, 12), "thumb_size": (248, 135), "time_pos": (14, 154), "name_pos": (14, 176), "text_color": "#cccccc", "text_size": 14, "show_name": True},
            },
            "load": {
                "bg": "assets/gui/main_menu.jpg",
                "overlay": "assets/gui/overlay/game_menu.png",
                "show_title": True,
                "title": "불러오기",
                "title_pos": (51, 29),
                "title_color": "#99ccff",
                "title_size": 32,
                "title_font": gui.interface_text_font,
                "content_pos": (346, 72),
                "content_size": (896, 598),
                "buttons": [{"id": "nav_history", "label": "기록", "visible": True, "pos": (51, 216), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_save", "label": "저장", "visible": True, "pos": (51, 252), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_load", "label": "불러오기", "visible": True, "pos": (51, 288), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_prefs", "label": "설정", "visible": True, "pos": (51, 324), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_main", "label": "타이틀로", "visible": True, "pos": (51, 360), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_about", "label": "정보", "visible": True, "pos": (51, 396), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_help", "label": "도움말", "visible": True, "pos": (51, 432), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_quit", "label": "종료", "visible": True, "pos": (51, 468), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_return", "label": "돌아가기", "visible": True, "pos": (51, 648), "size": (128, 36), "idle": None, "hover": None, "font": None}],
                "style": {"color": "#888888", "hover": "#ffffff", "size": 22, "font": gui.interface_text_font},
                "layers": [],
                "mode": "menu",
                "panel_pos": (154, 58),
                "panel_size": (973, 576),
                "panel_color": "#000000b3",
                "panel_image": None,
                "slots": {"layout": "grid3x2", "cols": 3, "rows": 2, "count": 6, "slot_size": (275, 198), "spacing": 18, "idle": "assets/gui/button/slot_idle_background.png", "hover": "assets/gui/button/slot_hover_background.png", "thumb_pos": (14, 12), "thumb_size": (248, 135), "time_pos": (14, 154), "name_pos": (14, 176), "text_color": "#cccccc", "text_size": 14, "show_name": True},
            },
            "preferences": {
                "bg": "assets/gui/main_menu.jpg",
                "overlay": "assets/gui/overlay/game_menu.png",
                "show_title": True,
                "title": "설정",
                "title_pos": (51, 29),
                "title_color": "#99ccff",
                "title_size": 32,
                "title_font": gui.interface_text_font,
                "content_pos": (346, 72),
                "content_size": (896, 598),
                "buttons": [{"id": "nav_history", "label": "기록", "visible": True, "pos": (51, 216), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_save", "label": "저장", "visible": True, "pos": (51, 252), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_load", "label": "불러오기", "visible": True, "pos": (51, 288), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_prefs", "label": "설정", "visible": True, "pos": (51, 324), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_main", "label": "타이틀로", "visible": True, "pos": (51, 360), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_about", "label": "정보", "visible": True, "pos": (51, 396), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_help", "label": "도움말", "visible": True, "pos": (51, 432), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_quit", "label": "종료", "visible": True, "pos": (51, 468), "size": (128, 36), "idle": None, "hover": None, "font": None}, {"id": "nav_return", "label": "돌아가기", "visible": True, "pos": (51, 648), "size": (128, 36), "idle": None, "hover": None, "font": None}],
                "style": {"color": "#888888", "hover": "#ffffff", "size": 22, "font": gui.interface_text_font},
                "layers": [],
                "mode": "menu",
                "panel_pos": (154, 58),
                "panel_size": (973, 576),
                "panel_color": "#000000b3",
                "panel_image": None,
                "slots": None,
            },
        },
        "plugin_layers": {},
    },
    }

    def rn_get_ui():
        # The main menu runs before `default` values exist, so fall back to the project's preset.
        import store
        key = getattr(store, "rn_active_ui", RN_UI_DEFAULT)
        return RN_UI_PRESETS.get(key) or RN_UI_PRESETS[RN_UI_DEFAULT]

    def rn_history_overlay():
        return rn_get_ui()["menus"].get("history", {}).get("mode") == "overlay"

    def rn_button_action(bid):
        if bid == "start":
            return Start()
        if bid in ("load", "q_load", "nav_load"):
            return ShowMenu("load")
        if bid in ("preferences", "q_prefs", "nav_prefs"):
            return ShowMenu("preferences")
        if bid in ("about", "nav_about"):
            return ShowMenu("about")
        if bid in ("help", "nav_help"):
            return ShowMenu("help")
        if bid in ("quit", "nav_quit"):
            return Quit(confirm=not main_menu)
        if bid == "q_rollback":
            return Rollback()
        if bid == "q_history":
            return Show("rn_history_overlay") if rn_history_overlay() else ShowMenu("history")
        if bid == "nav_history":
            return ShowMenu("history")
        if bid == "q_skip":
            return Skip()
        if bid == "q_auto":
            return Preference("auto-forward", "toggle")
        if bid in ("q_save", "nav_save"):
            return ShowMenu("save")
        if bid == "nav_main":
            return MainMenu()
        if bid == "nav_return":
            return Return()
        return NullAction()

    def rn_button_allowed(bid):
        if bid in ("quit", "nav_quit"):
            return renpy.variant("pc")
        if bid in ("help", "nav_help"):
            return renpy.variant("pc") or (renpy.variant("web") and not renpy.variant("mobile"))
        if bid in ("nav_history", "nav_save", "nav_main"):
            return not main_menu
        return True

    def rn_custom_action(action, arg):
        if action == "jump":
            return Start(arg) if main_menu else Jump(arg)
        if action == "show_screen":
            return Show(arg)
        if action == "url":
            return OpenURL(arg)
        mapping = {
            "start": "start", "load": "load", "save": "q_save", "preferences": "preferences",
            "history": "q_history", "main_menu": "nav_main", "quit": "quit", "return": "nav_return",
            "rollback": "q_rollback", "skip": "q_skip", "auto": "q_auto",
        }
        return rn_button_action(mapping.get(action, ""))

screen rn_button(b, act, st):
    if b["idle"]:
        imagebutton:
            pos b["pos"]
            idle Transform(b["idle"], xysize=b["size"])
            hover Transform(b["hover"], xysize=b["size"])
            action act
    else:
        textbutton b["label"]:
            pos b["pos"]
            padding (0, 0)
            background None
            action act
            text_color st["color"]
            text_hover_color st["hover"]
            text_size st["size"]
            text_font (b["font"] or st["font"])

screen rn_layers(layers):
    for _l in layers:
        if _l["kind"] == "image":
            add Transform(_l["img"], xysize=_l["size"]) pos _l["pos"]
        elif _l["kind"] == "text":
            text _l["text"] pos _l["pos"] color _l["color"] size _l["tsize"] font _l["font"]
        elif _l["kind"] == "button":
            use rn_button(_l, rn_custom_action(_l["action"], _l["arg"]), _l["style"])
        elif _l["kind"] == "plugin":
            fixed:
                pos _l["pos"]
                xysize _l["size"]
                use expression _l["screen"]

screen rn_plugin_layers(name):
    use rn_layers(rn_get_ui()["plugin_layers"].get(name, []))

screen say(who, what):
    $ _ui = rn_get_ui()

    window:
        id "window"
        background None
        padding (0, 0)
        pos (0, 0)
        anchor (0, 0)
        xysize (config.screen_width, config.screen_height)

        add Transform(_ui["textbox"], xysize=_ui["textbox_size"]) pos _ui["textbox_pos"]

        use rn_layers(_ui["layers"])

        if who is not None:
            window:
                id "namebox"
                style "namebox"
                pos _ui["namebox_pos"]
                anchor (0, 0)
                background Frame(_ui["namebox"], gui.namebox_borders, tile=gui.namebox_tile)
                text who id "who" color _ui["name_color"] size _ui["name_size"]

        text what id "what" pos _ui["dialogue_pos"] anchor (0, 0) xsize _ui["dialogue_width"] color _ui["dialogue_color"] size _ui["dialogue_size"]

screen choice(items):
    $ _ui = rn_get_ui()
    style_prefix "choice"

    vbox:
        pos _ui["choice_pos"]
        anchor (0.5, 0.5)
        for i in items:
            textbutton i.caption:
                action i.action
                xsize _ui["choice_width"]
                background Frame(_ui["choice_idle"], gui.choice_button_borders, tile=gui.button_tile)
                hover_background Frame(_ui["choice_hover"], gui.choice_button_borders, tile=gui.button_tile)
                text_color _ui["choice_color"]
                text_hover_color _ui["choice_hover_color"]
                text_size _ui["choice_size"]

screen quick_menu():
    zorder 100
    $ _ui = rn_get_ui()

    if quick_menu and _ui["show_quick_menu"] and not renpy.get_screen("rn_history_overlay"):
        for _b in _ui["quick"]:
            if _b["visible"]:
                use rn_button(_b, rn_button_action(_b["id"]), _ui["quick_style"])

screen main_menu():
    tag menu
    $ _t = rn_get_ui()["title"]

    add Transform(_t["bg"], fit="cover")
    if _t["overlay"]:
        add Transform(_t["overlay"], xysize=(config.screen_width, config.screen_height))
    use rn_layers(_t["layers"])
    if _t["logo"]:
        add Transform(_t["logo"], xysize=_t["logo_size"], fit="contain") pos _t["logo_pos"]
    if _t["show_text"]:
        text _t["text"] pos _t["text_pos"] color _t["text_color"] size _t["text_size"] bold True font _t["font"] outlines [(2, "#000000aa", 0, 2)]
        if _t["subtitle"]:
            text _t["subtitle"] pos _t["subtitle_pos"] color "#e2e8f0" size _t["subtitle_size"] font _t["subtitle_font"] outlines [(1, "#000000aa", 0, 1)]
        if _t["show_version"]:
            text "v[config.version]" pos _t["version_pos"] color "#cbd5e1" size 18

    for _b in _t["buttons"]:
        if _b["visible"] and rn_button_allowed(_b["id"]):
            use rn_button(_b, rn_button_action(_b["id"]), _t["style"])

screen game_menu(title, scroll=None, yinitial=0.0, spacing=0):
    style_prefix "game_menu"
    $ _ui = rn_get_ui()
    $ _sn = renpy.current_screen().screen_name[0]
    $ _gm = _ui["menus"].get(_sn) or _ui["menus"]["preferences"]

    add Transform(_gm["bg"], fit="cover")
    if _gm["overlay"]:
        add Transform(_gm["overlay"], xysize=(config.screen_width, config.screen_height))
    use rn_layers(_gm["layers"])

    frame:
        background None
        padding (0, 0)
        pos _gm["content_pos"]
        xysize _gm["content_size"]

        if scroll == "viewport":
            viewport:
                yinitial yinitial
                scrollbars "vertical"
                mousewheel True
                draggable True
                pagekeys True
                side_yfill True
                vbox:
                    spacing spacing
                    transclude
        elif scroll == "vpgrid":
            vpgrid:
                cols 1
                yinitial yinitial
                scrollbars "vertical"
                mousewheel True
                draggable True
                pagekeys True
                side_yfill True
                spacing spacing
                transclude
        else:
            transclude

    for _b in _gm["buttons"]:
        if _b["visible"] and rn_button_allowed(_b["id"]):
            use rn_button(_b, rn_button_action(_b["id"]), _gm["style"])

    if _gm["show_title"]:
        text (_gm["title"] or title) pos _gm["title_pos"] color _gm["title_color"] size _gm["title_size"] font _gm["title_font"]

    if main_menu:
        key "game_menu" action ShowMenu("main_menu")

## Save / load slots: grid pages (3x2, 4x3) or a scrolling list, with the slot parts placed per preset.
screen file_slots(title):
    default page_name_value = FilePageNameInputValue(pattern=_("페이지 {}"), auto=_("자동 저장"), quick=_("빠른 저장"))
    $ _menu = rn_get_ui()["menus"].get(renpy.current_screen().screen_name[0]) or rn_get_ui()["menus"]["save"]
    $ _fs = _menu.get("slots") or rn_get_ui()["menus"]["save"]["slots"]

    use game_menu(title):
        fixed:
            button:
                style "page_label"
                key_events True
                xalign 0.5
                action page_name_value.Toggle()
                input:
                    style "page_label_text"
                    value page_name_value

            if _fs["layout"] == "list":
                viewport:
                    xalign 0.5
                    ypos 60
                    xsize _fs["slot_size"][0] + 30
                    ysize max(100, _menu["content_size"][1] - 130)
                    scrollbars "vertical"
                    mousewheel True
                    draggable True
                    vbox:
                        spacing _fs["spacing"]
                        for _i in range(_fs["count"]):
                            use rn_file_slot(_i + 1, _fs)
            else:
                grid _fs["cols"] _fs["rows"]:
                    xalign 0.5
                    ypos 60
                    spacing _fs["spacing"]
                    for _i in range(_fs["cols"] * _fs["rows"]):
                        use rn_file_slot(_i + 1, _fs)

            hbox:
                style_prefix "page"
                xalign 0.5
                yalign 1.0
                spacing gui.page_spacing
                textbutton _("<") action FilePagePrevious()
                if config.has_autosave:
                    textbutton _("{#auto_page}A") action FilePage("auto")
                if config.has_quicksave:
                    textbutton _("{#quick_page}Q") action FilePage("quick")
                for _page in range(1, 10):
                    textbutton "[_page]" action FilePage(_page)
                textbutton _(">") action FilePageNext()

screen rn_file_slot(slot, fs):
    button:
        xysize fs["slot_size"]
        padding (0, 0)
        background (Transform(fs["idle"], xysize=fs["slot_size"]) if fs["idle"] else None)
        hover_background (Transform(fs["hover"], xysize=fs["slot_size"]) if fs["hover"] else None)
        action FileAction(slot)
        key "save_delete" action FileDelete(slot)
        fixed:
            add Transform(FileScreenshot(slot), xysize=fs["thumb_size"]) pos fs["thumb_pos"]
            text FileTime(slot, format=_("{#file_time}%Y-%m-%d %H:%M"), empty=_("빈 슬롯")) pos fs["time_pos"] color fs["text_color"] size fs["text_size"]
            if fs["show_name"]:
                text FileSaveName(slot) pos fs["name_pos"] color fs["text_color"] size fs["text_size"]

## History as a window over the running game (when the preset chooses "overlay").
screen rn_history_overlay():
    modal True
    zorder 150
    $ _gm = rn_get_ui()["menus"]["history"]
    key "game_menu" action Hide("rn_history_overlay")

    if _gm["panel_image"]:
        add Transform(_gm["panel_image"], xysize=_gm["panel_size"]) pos _gm["panel_pos"]
    else:
        add Solid(_gm["panel_color"], xysize=_gm["panel_size"]) pos _gm["panel_pos"]
    use rn_layers(_gm["layers"])

    viewport:
        pos _gm["content_pos"]
        xysize _gm["content_size"]
        scrollbars "vertical"
        mousewheel True
        draggable True
        yinitial 1.0
        vbox:
            spacing 14
            for _h in _history_list:
                vbox:
                    if _h.who:
                        text _h.who substitute False color _h.who_args.get("color", "#99ccff") size gui.name_text_size
                    text _h.what substitute False size gui.text_size
            if not _history_list:
                text _("기록이 없습니다.")

    if _gm["show_title"]:
        text (_gm["title"] or _("기록")) pos _gm["title_pos"] color _gm["title_color"] size _gm["title_size"] font _gm["title_font"]

    for _b in _gm["buttons"]:
        if _b["visible"] and _b["id"] == "nav_return":
            use rn_button(_b, Hide("rn_history_overlay"), _gm["style"])
