add_subdirectory(unit)

# Tests of the browser build's asset tooling: tools/web-assets.py (Python) and
# web/supertux-assets.js (Node, ES modules). Skipped when the interpreter is missing.
find_program(SUPERTUX_PYTHON NAMES python3 python)
if(SUPERTUX_PYTHON)
  add_test(NAME web_assets_python
    COMMAND ${SUPERTUX_PYTHON} -I -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/web -p "test_*.py"
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/web)
endif()
find_program(SUPERTUX_NODE NAMES node nodejs)
if(SUPERTUX_NODE)
  add_test(NAME web_assets_js
    COMMAND ${SUPERTUX_NODE} --test ${CMAKE_CURRENT_SOURCE_DIR}/web/assets.test.mjs)
endif()
