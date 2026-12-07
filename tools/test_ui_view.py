import re
import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]
SOURCE_PATH = PROJECT / "components/ui_view/ui_view.c"


def function(source, name):
    match = re.search(r"^static .*?\b" + re.escape(name) + r"\([^\n]*", source,
                      re.MULTILINE)
    if match is None:
        raise AssertionError("missing function: " + name)
    end = source.find("\n}\n", match.start())
    if end < 0:
        raise AssertionError("unterminated function: " + name)
    return source[match.start():end]


class UiViewContractTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = SOURCE_PATH.read_text(encoding="utf-8")

    def test_free_recipe_header_is_fully_centered_without_a_badge(self):
        header = function(self.source, "recipe_header")
        self.assertNotIn("free_badge", header)
        self.assertNotIn("badge", header)
        self.assertRegex(header, r"data->recipe_name,\s*0,\s*0,\s*UI_SAFE_SIZE")
        self.assertIn("LV_TEXT_ALIGN_CENTER", header)

    def test_settings_title_is_centered_across_the_content_area(self):
        settings = function(self.source, "build_settings")
        self.assertRegex(
            settings,
            r"text\(safe,\s*data->title,\s*0,\s*0,\s*UI_SAFE_SIZE,"
            r"[^;]*LV_TEXT_ALIGN_CENTER",
        )

    def test_edit_screen_uses_a_dark_warm_background_and_light_text(self):
        shell = function(self.source, "build_shell")
        self.assertIn("UI_EDIT_BACKGROUND", shell)
        self.assertIn("data->screen == UI_SCREEN_EDIT", shell)
        self.assertRegex(self.source, r"#define UI_EDIT_BACKGROUND\s+0x302a1c")
        self.assertRegex(self.source, r"#define UI_EDIT_TEXT\s+0xf5ead2")
        self.assertRegex(self.source, r"#define UI_EDIT_MUTED\s+0xcbbf9f")

    def test_numeric_editing_blinks_without_a_highlight_rectangle(self):
        edit = function(self.source, "build_edit")
        self.assertIn("edit_value_visible", edit)
        self.assertNotIn("background = container", edit)
        self.assertNotIn("LV_OPA_COVER : 23", edit)
        self.assertNotRegex(edit, r"lv_obj_set_style_bg_opa\([^;]*,\s*23\s*,")

    def test_step_numbers_are_centered_in_an_amber_filled_current_circle(self):
        edit = function(self.source, "build_edit")
        self.assertNotIn("data->step_count > 1", edit)
        self.assertIn("i < data->step_tab_count", edit)
        self.assertIn("lv_obj_set_style_radius(tab, LV_RADIUS_CIRCLE, 0)", edit)
        self.assertIn("lv_obj_set_style_bg_color(tab, color(UI_EDIT_ACCENT), 0)", edit)
        self.assertIn("lv_obj_set_style_bg_opa(tab, LV_OPA_COVER, 0)", edit)
        self.assertIn("lv_obj_center(step_label)", edit)
        self.assertIn("color(UI_EDIT_SELECTED_TEXT)", edit)

    def test_add_and_delete_confirmations_share_the_same_view(self):
        edit = function(self.source, "build_edit")
        self.assertIn("data->add_confirmation || data->delete_confirmation", edit)

    def test_empty_step_page_actions_do_not_render_placeholder_buttons(self):
        controls = function(self.source, "common_controls")
        self.assertRegex(
            controls,
            r"if \(data->action\[0\] != '\\0'\)\s*"
            r"\{\s*action_button\(view, safe, data, false\);",
        )

    def test_touch_release_uses_the_tested_two_axis_swipe_mapper(self):
        root_event = function(self.source, "root_event")
        self.assertIn("view->press_y = point.y", root_event)
        self.assertIn("input_mapper_swipe", root_event)
        self.assertIn("view->previous.metric_index == 4", root_event)
        self.assertIn("APP_INPUT_SWIPE", root_event)
        self.assertNotIn("abs(delta)", root_event)

    def test_confirmation_pages_accept_vertical_but_not_horizontal_swipes(self):
        root_event = function(self.source, "root_event")
        self.assertIn("const bool confirmation", root_event)
        self.assertRegex(
            root_event,
            r"input\.type == APP_INPUT_SWIPE\s*&&\s*!confirmation",
        )
        self.assertRegex(
            root_event,
            r"input\.type != APP_INPUT_SWIPE\s*&&\s*"
            r"view->previous\.metric_index == 4",
        )

    def test_playback_pages_bind_current_or_upcoming_step_ordinals(self):
        for builder in ("build_running", "build_preparing", "build_waiting"):
            with self.subTest(builder=builder):
                self.assertIn("data->step_ordinal", function(self.source, builder))
        self.assertNotIn("data->step_label", function(self.source, "build_running"))

    def test_waiting_view_removes_step_name_and_centers_the_grind_readout(self):
        waiting = function(self.source, "build_waiting")
        self.assertNotIn("data->subtitle", waiting)
        self.assertRegex(
            waiting,
            r"text\(safe,\s*data->grind_value,\s*0,\s*76,\s*UI_SAFE_SIZE,"
            r"\s*74,[^;]*LV_TEXT_ALIGN_CENTER",
        )
        self.assertRegex(
            waiting,
            r"text\(safe,\s*data->metric_label,\s*0,\s*150,\s*UI_SAFE_SIZE,"
            r"\s*22,[^;]*LV_TEXT_ALIGN_CENTER",
        )

    def test_completion_check_icon_uses_the_page_tone(self):
        complete = function(self.source, "build_complete")
        self.assertIn(
            "icon(safe, &ui_icon_check_24, 153, 47, tone(data->tone))",
            complete,
        )
        self.assertNotIn("0x22c55e", complete)

    def test_completion_view_has_no_caption_or_step_summary(self):
        complete = function(self.source, "build_complete")
        self.assertNotIn("data->caption", complete)
        self.assertNotIn("summary_count", complete)
        self.assertNotIn("summary_labels", complete)
        self.assertNotIn("summary_status", complete)


if __name__ == "__main__":
    unittest.main()
