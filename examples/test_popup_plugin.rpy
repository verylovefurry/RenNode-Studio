# @rennode-plugin "테스트 팝업 플러그인" desc="GUI 버튼 또는 노드 실행 시 테스트 팝업을 표시합니다"
# @rennode-node id="test_popup" label="테스트 플러그인 팝업" desc="테스트용 팝업 화면 표시" tone="accent"
# @rennode-field key="message" label="표시 문구" type="text" default="테스트용 플러그인입니다"
# @rennode-emit call screen rn_test_plugin_popup(message={message}, called=True)
# @rennode-gui-screen name="rn_test_plugin_popup" label="테스트 팝업 화면"
# @rennode-gui-layer screen="say" name="테스트 팝업 버튼" kind="button" text="테스트 팝업" action="show_screen" action_arg="rn_test_plugin_popup" x="0.82" y="0.04" w="0.14" h="0.06" color="#E5E7EB" hover_color="#87C8A7" text_size="22"

screen rn_test_plugin_popup(message="테스트용 플러그인입니다", called=False):
    modal True
    zorder 200

    add Solid("#00000088")

    frame:
        align (0.5, 0.5)
        xsize 520
        padding (32, 28)
        background "#151922F2"

        vbox:
            spacing 22
            xalign 0.5

            text message:
                xalign 0.5
                size 26
                color "#F3F4F6"

            textbutton "닫기":
                xalign 0.5
                padding (28, 10)
                background "#87C8A7"
                hover_background "#9ED7BA"
                text_color "#090C10"
                text_size 20
                action (Return() if called else Hide("rn_test_plugin_popup"))
