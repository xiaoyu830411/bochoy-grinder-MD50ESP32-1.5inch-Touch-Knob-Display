#!/bin/sh
set -eu

project_dir=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
build_dir="$project_dir/build/host-tests"
mkdir -p "$build_dir"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/crystal_proto/include" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_crystal_proto.c" \
    "$project_dir/components/crystal_proto/crystal_proto.c" \
    -o "$build_dir/test_crystal_proto"

"$build_dir/test_crystal_proto"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/grinder_device/include" \
    -I"$project_dir/components/fake_device/include" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_fake_device.c" \
    "$project_dir/components/grinder_device/grinder_device.c" \
    "$project_dir/components/fake_device/fake_device.c" \
    -o "$build_dir/test_fake_device"

"$build_dir/test_fake_device"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/grinder_device/include" \
    -I"$project_dir/components/fake_device/include" \
    -I"$project_dir/components/demo_device/include" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_demo_device.c" \
    "$project_dir/components/grinder_device/grinder_device.c" \
    "$project_dir/components/fake_device/fake_device.c" \
    "$project_dir/components/demo_device/demo_device.c" \
    -o "$build_dir/test_demo_device"

"$build_dir/test_demo_device"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/recipe_store/include" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_recipe_store.c" \
    "$project_dir/components/recipe_store/recipe_store.c" \
    -o "$build_dir/test_recipe_store"

"$build_dir/test_recipe_store"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/recipe_store/include" \
    -I"$project_dir/components/recipe_seed/include" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_recipe_seed.c" \
    "$project_dir/components/recipe_store/recipe_store.c" \
    "$project_dir/components/recipe_seed/recipe_seed.c" \
    -o "$build_dir/test_recipe_seed"

"$build_dir/test_recipe_seed"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/recipe_store/include" \
    -I"$project_dir/components/i18n/include" \
    -I"$project_dir/components/settings_store/include" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_settings_store.c" \
    "$project_dir/components/settings_store/settings_store.c" \
    -o "$build_dir/test_settings_store"

"$build_dir/test_settings_store"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/crystal_proto/include" \
    -I"$project_dir/components/grinder_device/include" \
    -I"$project_dir/components/grinder_session/include" \
    -I"$project_dir/components/settings_store/include" \
    -I"$project_dir/components/recipe_store/include" \
    -I"$project_dir/components/i18n/include" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_grinder_session.c" \
    "$project_dir/components/grinder_session/grinder_session.c" \
    "$project_dir/components/crystal_proto/crystal_proto.c" \
    "$project_dir/components/settings_store/settings_store.c" \
    -o "$build_dir/test_grinder_session"

"$build_dir/test_grinder_session"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/crystal_proto/include" \
    -I"$project_dir/components/grinder_device/include" \
    -I"$project_dir/components/grinder_session/include" \
    -I"$project_dir/components/crystal_device/include" \
    -I"$project_dir/components/settings_store/include" \
    -I"$project_dir/components/recipe_store/include" \
    -I"$project_dir/components/i18n/include" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_crystal_device.c" \
    "$project_dir/components/crystal_device/crystal_device.c" \
    "$project_dir/components/grinder_device/grinder_device.c" \
    "$project_dir/components/grinder_session/grinder_session.c" \
    "$project_dir/components/crystal_proto/crystal_proto.c" \
    "$project_dir/components/settings_store/settings_store.c" \
    -o "$build_dir/test_crystal_device"

"$build_dir/test_crystal_device"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/recipe_store/include" \
    -I"$project_dir/components/i18n/include" \
    -I"$project_dir/components/nvs_recipe_storage/include" \
    -I"$project_dir/tests/host/stubs" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_nvs_recipe_storage.c" \
    "$project_dir/components/nvs_recipe_storage/nvs_recipe_storage.c" \
    -o "$build_dir/test_nvs_recipe_storage"

"$build_dir/test_nvs_recipe_storage"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/actions/include" \
    -I"$project_dir/components/app_runtime/include" \
    -I"$project_dir/components/crystal_proto/include" \
    -I"$project_dir/components/crystal_device/include" \
    -I"$project_dir/components/grinder_session/include" \
    -I"$project_dir/components/grinder_device/include" \
    -I"$project_dir/components/fake_device/include" \
    -I"$project_dir/components/demo_device/include" \
    -I"$project_dir/components/recipe_store/include" \
    -I"$project_dir/components/recipe_seed/include" \
    -I"$project_dir/components/settings_store/include" \
    -I"$project_dir/components/i18n/include" \
    -I"$project_dir/components/ui_controller/include" \
    -I"$project_dir/components/input_mapper/include" \
    -I"$project_dir/tests/host/stubs" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_input_mapper.c" \
    "$project_dir/components/input_mapper/input_mapper.c" \
    -o "$build_dir/test_input_mapper"

"$build_dir/test_input_mapper"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/device_font/include" \
    -I"$project_dir/tests/host/stubs" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_device_font.c" \
    "$project_dir/components/device_font/device_font.c" \
    -o "$build_dir/test_device_font"

"$build_dir/test_device_font"

python3 -m unittest discover -s "$project_dir/tools/font_generator" -p 'test_*.py'
python3 -m unittest discover -s "$project_dir/tools" -p 'test_generate_icons.py'
python3 -m unittest discover -s "$project_dir/tools" -p 'test_partitions.py'
python3 -m unittest discover -s "$project_dir/tools" -p 'test_ui_view.py'
python3 -m unittest discover -s "$project_dir/tools" -p 'test_nimble_transport.py'
python3 -m unittest discover -s "$project_dir/tools" -p 'test_docs.py'

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/actions/include" \
    -I"$project_dir/components/grinder_device/include" \
    -I"$project_dir/components/fake_device/include" \
    -I"$project_dir/components/recipe_store/include" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_actions.c" \
    "$project_dir/components/actions/actions.c" \
    "$project_dir/components/grinder_device/grinder_device.c" \
    "$project_dir/components/fake_device/fake_device.c" \
    "$project_dir/components/recipe_store/recipe_store.c" \
    -o "$build_dir/test_actions"

"$build_dir/test_actions"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/actions/include" \
    -I"$project_dir/components/app_runtime/include" \
    -I"$project_dir/components/crystal_proto/include" \
    -I"$project_dir/components/crystal_device/include" \
    -I"$project_dir/components/grinder_session/include" \
    -I"$project_dir/components/grinder_device/include" \
    -I"$project_dir/components/fake_device/include" \
    -I"$project_dir/components/demo_device/include" \
    -I"$project_dir/components/recipe_store/include" \
    -I"$project_dir/components/recipe_seed/include" \
    -I"$project_dir/components/settings_store/include" \
    -I"$project_dir/components/i18n/include" \
    -I"$project_dir/components/ui_controller/include" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_app_runtime.c" \
    "$project_dir/components/actions/actions.c" \
    "$project_dir/components/app_runtime/app_runtime.c" \
    "$project_dir/components/crystal_proto/crystal_proto.c" \
    "$project_dir/components/crystal_device/crystal_device.c" \
    "$project_dir/components/grinder_session/grinder_session.c" \
    "$project_dir/components/grinder_device/grinder_device.c" \
    "$project_dir/components/fake_device/fake_device.c" \
    "$project_dir/components/demo_device/demo_device.c" \
    "$project_dir/components/recipe_store/recipe_store.c" \
    "$project_dir/components/recipe_seed/recipe_seed.c" \
    "$project_dir/components/settings_store/settings_store.c" \
    "$project_dir/components/i18n/i18n.c" \
    "$project_dir/components/ui_controller/ui_controller.c" \
    -o "$build_dir/test_app_runtime"

"$build_dir/test_app_runtime"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/actions/include" \
    -I"$project_dir/components/grinder_device/include" \
    -I"$project_dir/components/fake_device/include" \
    -I"$project_dir/components/demo_device/include" \
    -I"$project_dir/components/recipe_store/include" \
    -I"$project_dir/components/recipe_seed/include" \
    -I"$project_dir/components/settings_store/include" \
    -I"$project_dir/components/i18n/include" \
    -I"$project_dir/components/ui_controller/include" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_ui_controller.c" \
    "$project_dir/components/actions/actions.c" \
    "$project_dir/components/grinder_device/grinder_device.c" \
    "$project_dir/components/fake_device/fake_device.c" \
    "$project_dir/components/demo_device/demo_device.c" \
    "$project_dir/components/recipe_store/recipe_store.c" \
    "$project_dir/components/recipe_seed/recipe_seed.c" \
    "$project_dir/components/settings_store/settings_store.c" \
    "$project_dir/components/i18n/i18n.c" \
    "$project_dir/components/ui_controller/ui_controller.c" \
    -o "$build_dir/test_ui_controller"

"$build_dir/test_ui_controller"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/i18n/include" \
    -I"$project_dir/tests/host" \
    "$project_dir/tests/host/test_i18n.c" \
    "$project_dir/components/i18n/i18n.c" \
    -o "$build_dir/test_i18n"

"$build_dir/test_i18n"

${CC:-cc} \
    -std=c11 -Wall -Wextra -Werror -pedantic \
    -I"$project_dir/components/i18n/include" \
    "$project_dir/tools/check_i18n.c" \
    "$project_dir/components/i18n/i18n.c" \
    -o "$build_dir/check_i18n"

fixtures="$project_dir/tests/host/fixtures/i18n"
"$build_dir/check_i18n" "$fixtures/valid_zh.txt" "$fixtures/valid_en.txt"
if "$build_dir/check_i18n" "$fixtures/valid_zh.txt" "$fixtures/missing_key_en.txt"; then
    printf '%s\n' 'FAIL check_i18n: missing English key was accepted' >&2
    exit 1
fi
if "$build_dir/check_i18n" "$fixtures/valid_zh.txt" "$fixtures/invalid_en.txt"; then
    printf '%s\n' 'FAIL check_i18n: malformed English pack was accepted' >&2
    exit 1
fi
"$build_dir/check_i18n" \
    "$project_dir/components/i18n/lang/zh.txt" \
    "$project_dir/components/i18n/lang/en.txt"
printf '%s\n' 'PASS check_i18n: fixtures and runtime packs'
