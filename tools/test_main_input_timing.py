import re
import unittest
from pathlib import Path


class MainInputTimingTest(unittest.TestCase):
    def test_queued_input_carries_the_time_it_occurred(self):
        project_dir = Path(__file__).resolve().parents[1]
        header = (
            project_dir / "components/app_runtime/include/app_runtime.h"
        ).read_text()
        source = (project_dir / "main/main.c").read_text()
        queue_input = re.search(
            r"static void queue_input\([^;]*?\)\s*\{(?P<body>.*?)\n\}",
            source,
            re.DOTALL,
        )

        self.assertIn("uint32_t occurred_at_ms;", header)
        self.assertIsNotNone(queue_input)
        body = queue_input.group("body")
        self.assertIn("app_input_t timed_input = *input;", body)
        self.assertIn("timed_input.occurred_at_ms = now_ms();", body)
        self.assertIn("xQueueSend(input_queue, &timed_input, 0)", body)


if __name__ == "__main__":
    unittest.main()
