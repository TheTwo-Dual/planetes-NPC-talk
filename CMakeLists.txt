cmake_minimum_required(VERSION 3.16)
project(EnhancedDialogueAI VERSION 0.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(EDAI_ENABLE_LLAMA "Link llama.cpp for real GGUF inference" OFF)

add_library(platform STATIC)
target_include_directories(platform PUBLIC ${CMAKE_SOURCE_DIR}/include)

if(WIN32)
    target_sources(platform PRIVATE platform/win/PlatformWin.cpp)
    target_link_libraries(platform PRIVATE psapi)
else()
    target_sources(platform PRIVATE platform/linux/PlatformLinux.cpp)
endif()

add_executable(stage0_platform_test tests/stage0_platform_test.cpp)
target_link_libraries(stage0_platform_test PRIVATE platform)

add_library(input_validator STATIC src/InputValidator.cpp)
target_include_directories(input_validator PUBLIC ${CMAKE_SOURCE_DIR}/include)

add_executable(stage1_input_validator_test tests/stage1_input_validator_test.cpp)
target_link_libraries(stage1_input_validator_test PRIVATE input_validator)

add_library(tokenizer STATIC src/Tokenizer.cpp)
target_include_directories(tokenizer PUBLIC ${CMAKE_SOURCE_DIR}/include)

add_library(text_similarity STATIC src/TextSimilarity.cpp)
target_include_directories(text_similarity PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(text_similarity PUBLIC tokenizer)

add_executable(stage1_tokenizer_test tests/stage1_tokenizer_test.cpp)
target_link_libraries(stage1_tokenizer_test PRIVATE tokenizer)

add_library(knowledge_base STATIC src/KnowledgeBase.cpp)
target_include_directories(knowledge_base PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(knowledge_base PUBLIC tokenizer text_similarity)

add_executable(stage2_knowledgebase_test tests/stage2_knowledgebase_test.cpp)
target_link_libraries(stage2_knowledgebase_test PRIVATE knowledge_base)

add_library(dialogue_memory STATIC src/DialogueMemory.cpp)
target_include_directories(dialogue_memory PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(dialogue_memory PUBLIC input_validator)

add_executable(stage6_memory_test tests/stage6_memory_test.cpp)
target_link_libraries(stage6_memory_test PRIVATE dialogue_memory)

add_executable(stage7_memory_test tests/stage7_memory_test.cpp)
target_link_libraries(stage7_memory_test PRIVATE dialogue_memory)

add_library(user_profile STATIC src/UserProfile.cpp)
target_include_directories(user_profile PUBLIC ${CMAKE_SOURCE_DIR}/include)

add_library(persona STATIC src/Persona.cpp)
target_include_directories(persona PUBLIC ${CMAKE_SOURCE_DIR}/include)

add_executable(stage8_persona_test tests/stage8_persona_test.cpp)
target_link_libraries(stage8_persona_test PRIVATE persona)

add_library(lorebook STATIC src/Lorebook.cpp)
target_include_directories(lorebook PUBLIC ${CMAKE_SOURCE_DIR}/include)

add_executable(stage8_lorebook_test tests/stage8_lorebook_test.cpp)
target_link_libraries(stage8_lorebook_test PRIVATE lorebook)

add_library(memory_bank STATIC src/MemoryBank.cpp src/MemoryFacts.cpp src/RelationshipBook.cpp)
target_include_directories(memory_bank PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(memory_bank PUBLIC tokenizer input_validator text_similarity)

add_executable(stage9_memory_bank_test tests/stage9_memory_bank_test.cpp)
target_link_libraries(stage9_memory_bank_test PRIVATE memory_bank)

add_library(action_parser STATIC src/ActionParser.cpp)
target_include_directories(action_parser PUBLIC ${CMAKE_SOURCE_DIR}/include)

add_executable(stage6_profile_test tests/stage6_profile_test.cpp)
target_link_libraries(stage6_profile_test PRIVATE user_profile)

add_library(sentiment_analyzer STATIC src/SentimentAnalyzer.cpp)
target_include_directories(sentiment_analyzer PUBLIC ${CMAKE_SOURCE_DIR}/include)

add_executable(stage6_sentiment_test tests/stage6_sentiment_test.cpp)
target_link_libraries(stage6_sentiment_test PRIVATE sentiment_analyzer)

add_library(intelligent_cache STATIC src/IntelligentCache.cpp)
target_include_directories(intelligent_cache PUBLIC ${CMAKE_SOURCE_DIR}/include)

add_executable(stage6_cache_test tests/stage6_cache_test.cpp)
target_link_libraries(stage6_cache_test PRIVATE intelligent_cache)

add_library(feature_flags STATIC src/FeatureFlags.cpp)
target_include_directories(feature_flags PUBLIC ${CMAKE_SOURCE_DIR}/include)

add_library(game_context STATIC src/GameContext.cpp)
target_include_directories(game_context PUBLIC ${CMAKE_SOURCE_DIR}/include)

add_executable(stage17_game_context_test tests/stage17_game_context_test.cpp)
target_link_libraries(stage17_game_context_test PRIVATE game_context persona llm debug_commands response_generator knowledge_base)

add_executable(stage18_security_order_test tests/stage18_security_order_test.cpp)
target_link_libraries(stage18_security_order_test PRIVATE response_generator input_validator llm memory_bank persona knowledge_base feature_flags)

add_library(llm STATIC
    src/LlmConfig.cpp
    src/ContextAssembler.cpp
    src/PromptBuilder.cpp
    src/MockLlmEngine.cpp
    src/LlamaCppEngine.cpp
    src/IntentClassifier.cpp
    src/QueryRewriter.cpp
    src/MemorySummarizer.cpp
    src/StateParser.cpp
    src/JsonReply.cpp
)
target_include_directories(llm PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(llm PUBLIC knowledge_base dialogue_memory user_profile persona lorebook feature_flags memory_bank game_context action_parser input_validator)

if(EDAI_ENABLE_LLAMA)
    if(NOT EXISTS "${CMAKE_SOURCE_DIR}/third_party/llama.cpp/CMakeLists.txt")
        message(FATAL_ERROR "EDAI_ENABLE_LLAMA=ON, but third_party/llama.cpp is missing. Clone llama.cpp into third_party/llama.cpp first. See the stage-5 Win7 guide.")
    endif()

    # Win7 + TDM-GCC / MinGW: CPU-only, no CUDA/Vulkan/OpenMP/CURL/server.
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(GGML_NATIVE OFF CACHE BOOL "Do not use -march=native" FORCE)
    set(GGML_AVX ON CACHE BOOL "" FORCE)
    set(GGML_AVX2 ON CACHE BOOL "i3-6100 has AVX2" FORCE)
    set(GGML_AVX512 OFF CACHE BOOL "" FORCE)
    set(GGML_OPENMP OFF CACHE BOOL "Avoid libgomp-1.dll on Win7 MinGW" FORCE)
    set(GGML_CUDA OFF CACHE BOOL "CPU-only" FORCE)
    set(GGML_VULKAN OFF CACHE BOOL "" FORCE)
    set(GGML_HIP OFF CACHE BOOL "" FORCE)
    set(GGML_METAL OFF CACHE BOOL "" FORCE)
    set(GGML_BLAS OFF CACHE BOOL "" FORCE)
    set(LLAMA_CURL OFF CACHE BOOL "Win7 has no reliable libcurl stack" FORCE)
    set(LLAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(LLAMA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(LLAMA_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    set(LLAMA_BUILD_SERVER OFF CACHE BOOL "cpp-httplib after 2025-09 needs Win8 APIs" FORCE)

    if(WIN32)
        add_compile_definitions(_WIN32_WINNT=0x0601 WINVER=0x0601)
    endif()

    add_subdirectory(third_party/llama.cpp EXCLUDE_FROM_ALL)
    target_compile_definitions(llm PUBLIC EDAI_ENABLE_LLAMA)
    target_link_libraries(llm PUBLIC llama)
endif()

add_library(response_generator STATIC src/ResponseGenerator.cpp)
target_include_directories(response_generator PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(response_generator PUBLIC tokenizer knowledge_base llm intelligent_cache memory_bank action_parser feature_flags input_validator persona)

add_library(scenario_eval_lib STATIC src/ScenarioEval.cpp)
target_include_directories(scenario_eval_lib PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(scenario_eval_lib PUBLIC response_generator llm memory_bank persona knowledge_base feature_flags)

add_executable(scenario_eval tools/scenario_eval.cpp)
target_link_libraries(scenario_eval PRIVATE scenario_eval_lib llm)
if(MINGW)
    target_link_options(scenario_eval PRIVATE -static-libgcc -static-libstdc++)
endif()

add_library(debug_commands STATIC src/DebugCommands.cpp)
target_include_directories(debug_commands PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(debug_commands PUBLIC persona lorebook memory_bank intelligent_cache llm response_generator feature_flags game_context)

add_executable(edai src/main.cpp)
target_link_libraries(edai PRIVATE input_validator tokenizer knowledge_base response_generator llm intelligent_cache dialogue_memory user_profile sentiment_analyzer persona lorebook memory_bank platform debug_commands feature_flags)
if(MINGW)
    target_link_options(edai PRIVATE -static-libgcc -static-libstdc++)
endif()

add_executable(stage3_integration_test tests/stage3_integration_test.cpp)
target_link_libraries(stage3_integration_test PRIVATE input_validator tokenizer knowledge_base response_generator)

add_executable(stage4_prompt_test tests/stage4_prompt_test.cpp)
target_link_libraries(stage4_prompt_test PRIVATE response_generator llm knowledge_base)

add_executable(stage6_prompt_integration_test tests/stage6_prompt_integration_test.cpp)
target_link_libraries(stage6_prompt_integration_test PRIVATE llm sentiment_analyzer user_profile dialogue_memory knowledge_base)

add_executable(stage7_hybrid_memory_test tests/stage7_hybrid_memory_test.cpp)
target_link_libraries(stage7_hybrid_memory_test PRIVATE llm dialogue_memory knowledge_base)

add_executable(stage7_stream_test tests/stage7_stream_test.cpp)
target_link_libraries(stage7_stream_test PRIVATE response_generator llm knowledge_base)

add_executable(stage8_persona_lore_test tests/stage8_persona_lore_test.cpp)
target_link_libraries(stage8_persona_lore_test PRIVATE llm persona lorebook knowledge_base)

add_executable(stage9_memory_tool_test tests/stage9_memory_tool_test.cpp)
target_link_libraries(stage9_memory_tool_test PRIVATE response_generator llm memory_bank persona knowledge_base)

add_executable(stage10_state_tool_test tests/stage10_state_tool_test.cpp)
target_link_libraries(stage10_state_tool_test PRIVATE response_generator llm persona knowledge_base action_parser)

add_executable(stage10_auto_memory_test tests/stage10_auto_memory_test.cpp)
target_link_libraries(stage10_auto_memory_test PRIVATE response_generator llm memory_bank knowledge_base)

add_executable(stage11_debug_flags_test tests/stage11_debug_flags_test.cpp)
target_link_libraries(stage11_debug_flags_test PRIVATE debug_commands response_generator llm persona lorebook memory_bank intelligent_cache knowledge_base feature_flags)

add_executable(stage12_layered_kb_test tests/stage12_layered_kb_test.cpp)
target_link_libraries(stage12_layered_kb_test PRIVATE knowledge_base persona llm debug_commands)

add_executable(stage13_persona_fields_test tests/stage13_persona_fields_test.cpp)
target_link_libraries(stage13_persona_fields_test PRIVATE debug_commands llm persona knowledge_base)

add_executable(stage14_15_self_awareness_test tests/stage14_15_self_awareness_test.cpp)
target_link_libraries(stage14_15_self_awareness_test PRIVATE debug_commands response_generator llm persona knowledge_base)

add_executable(stage19_auto_end_test tests/stage19_auto_end_test.cpp)
target_link_libraries(stage19_auto_end_test PRIVATE debug_commands response_generator llm persona knowledge_base)

add_executable(stage20_query_rewrite_test tests/stage20_query_rewrite_test.cpp)
target_link_libraries(stage20_query_rewrite_test PRIVATE debug_commands llm knowledge_base feature_flags persona)

add_executable(stage21_llm_summary_test tests/stage21_llm_summary_test.cpp)
target_link_libraries(stage21_llm_summary_test PRIVATE memory_bank debug_commands llm feature_flags)

add_executable(stage22_emote_test tests/stage22_emote_test.cpp)
target_link_libraries(stage22_emote_test PRIVATE debug_commands response_generator llm memory_bank feature_flags knowledge_base)

add_executable(stage23_perf_test tests/stage23_perf_test.cpp)
target_link_libraries(stage23_perf_test PRIVATE llm knowledge_base memory_bank tokenizer)

add_executable(stage15_memory_hierarchy_test tests/stage15_memory_hierarchy_test.cpp)
target_link_libraries(stage15_memory_hierarchy_test PRIVATE memory_bank debug_commands llm knowledge_base)

add_executable(stage16_memory_distortion_test tests/stage16_memory_distortion_test.cpp)
target_link_libraries(stage16_memory_distortion_test PRIVATE memory_bank response_generator llm knowledge_base)

add_executable(stage25_token_budget_tool_test tests/stage25_token_budget_tool_test.cpp)
target_link_libraries(stage25_token_budget_tool_test PRIVATE response_generator llm memory_bank persona knowledge_base action_parser lorebook dialogue_memory)

add_executable(17_2_two_stage_tool_test tests/17_2_two_stage_tool_test.cpp)
target_link_libraries(17_2_two_stage_tool_test PRIVATE response_generator llm memory_bank persona knowledge_base action_parser)

add_executable(17_5_router_engine_test tests/17_5_router_engine_test.cpp)
target_link_libraries(17_5_router_engine_test PRIVATE llm knowledge_base feature_flags)

add_executable(17_5_post_process_test tests/17_5_post_process_test.cpp)
target_link_libraries(17_5_post_process_test PRIVATE response_generator llm knowledge_base memory_bank)

add_executable(24_state_parser_test tests/24_state_parser_test.cpp)
target_link_libraries(24_state_parser_test PRIVATE llm game_context)

add_executable(17_6_rp_optimization_test tests/17_6_rp_optimization_test.cpp)
target_link_libraries(17_6_rp_optimization_test PRIVATE llm knowledge_base feature_flags)

add_executable(stage26_json_output_test tests/stage26_json_output_test.cpp)
target_link_libraries(stage26_json_output_test PRIVATE response_generator llm memory_bank persona knowledge_base game_context)

add_executable(stage27_memory_context_test tests/stage27_memory_context_test.cpp)
target_link_libraries(stage27_memory_context_test PRIVATE response_generator llm memory_bank dialogue_memory intelligent_cache feature_flags knowledge_base game_context)

add_executable(stage28_memory_event_eval_test tests/stage28_memory_event_eval_test.cpp)
target_link_libraries(stage28_memory_event_eval_test PRIVATE response_generator llm memory_bank intelligent_cache feature_flags knowledge_base game_context)

add_executable(stage29_memory_facts_test tests/stage29_memory_facts_test.cpp)
target_link_libraries(stage29_memory_facts_test PRIVATE memory_bank)

add_executable(stage30_relationship_test tests/stage30_relationship_test.cpp)
target_link_libraries(stage30_relationship_test PRIVATE memory_bank)

add_executable(stage31_phase3_memory_test tests/stage31_phase3_memory_test.cpp)
target_link_libraries(stage31_phase3_memory_test PRIVATE memory_bank)

add_executable(stage32_schedule_gossip_test tests/stage32_schedule_gossip_test.cpp)
target_link_libraries(stage32_schedule_gossip_test PRIVATE memory_bank)

add_executable(stage33_relation_event_test tests/stage33_relation_event_test.cpp)
target_link_libraries(stage33_relation_event_test PRIVATE memory_bank)

add_executable(stage34_prompt_injection_test tests/stage34_prompt_injection_test.cpp)
target_link_libraries(stage34_prompt_injection_test PRIVATE response_generator)

add_executable(stage35_file_lock_test tests/stage35_file_lock_test.cpp)
target_include_directories(stage35_file_lock_test PRIVATE ${CMAKE_SOURCE_DIR}/include)

add_executable(stage36_persistence_health_test tests/stage36_persistence_health_test.cpp)
target_link_libraries(stage36_persistence_health_test PRIVATE memory_bank)

add_executable(stage37_p0_contract_test tests/stage37_p0_contract_test.cpp)
target_link_libraries(stage37_p0_contract_test PRIVATE llm memory_bank)

add_executable(stage38_golden_prompt_test tests/stage38_golden_prompt_test.cpp)
target_link_libraries(stage38_golden_prompt_test PRIVATE llm memory_bank)
target_compile_definitions(stage38_golden_prompt_test PRIVATE
    EDAI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

add_executable(stage39_schema_migration_test tests/stage39_schema_migration_test.cpp)
target_link_libraries(stage39_schema_migration_test PRIVATE memory_bank persona)

add_executable(stage40_context_assembler_test tests/stage40_context_assembler_test.cpp)
target_link_libraries(stage40_context_assembler_test PRIVATE debug_commands llm memory_bank)

add_executable(stage41_priority_budget_test tests/stage41_priority_budget_test.cpp)
target_link_libraries(stage41_priority_budget_test PRIVATE llm)

add_executable(stage42_roadmap_p2_test tests/stage42_roadmap_p2_test.cpp)
target_link_libraries(stage42_roadmap_p2_test PRIVATE knowledge_base memory_bank text_similarity)

add_executable(stage43_prefix_layout_test tests/stage43_prefix_layout_test.cpp)
target_link_libraries(stage43_prefix_layout_test PRIVATE llm)
target_compile_definitions(stage43_prefix_layout_test PRIVATE
    EDAI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

enable_testing()
set(EDAI_TEST_TARGETS
    stage0_platform_test
    stage1_input_validator_test
    stage1_tokenizer_test
    stage2_knowledgebase_test
    stage6_memory_test
    stage7_memory_test
    stage8_persona_test
    stage8_lorebook_test
    stage9_memory_bank_test
    stage6_profile_test
    stage6_sentiment_test
    stage6_cache_test
    stage17_game_context_test
    stage18_security_order_test
    stage3_integration_test
    stage4_prompt_test
    stage6_prompt_integration_test
    stage7_hybrid_memory_test
    stage7_stream_test
    stage8_persona_lore_test
    stage9_memory_tool_test
    stage10_state_tool_test
    stage10_auto_memory_test
    stage11_debug_flags_test
    stage12_layered_kb_test
    stage13_persona_fields_test
    stage14_15_self_awareness_test
    stage19_auto_end_test
    stage20_query_rewrite_test
    stage21_llm_summary_test
    stage22_emote_test
    stage23_perf_test
    stage15_memory_hierarchy_test
    stage16_memory_distortion_test
    stage25_token_budget_tool_test
    17_2_two_stage_tool_test
    17_5_router_engine_test
    17_5_post_process_test
    24_state_parser_test
    17_6_rp_optimization_test
    stage26_json_output_test
    stage27_memory_context_test
    stage28_memory_event_eval_test
    stage29_memory_facts_test
    stage30_relationship_test
    stage31_phase3_memory_test
    stage32_schedule_gossip_test
    stage33_relation_event_test
    stage34_prompt_injection_test
    stage35_file_lock_test
    stage36_persistence_health_test
    stage37_p0_contract_test
    stage38_golden_prompt_test
    stage39_schema_migration_test
    stage40_context_assembler_test
    stage41_priority_budget_test
    stage42_roadmap_p2_test
    stage43_prefix_layout_test
)
foreach(test_name IN LISTS EDAI_TEST_TARGETS)
    if(TARGET ${test_name})
        add_test(NAME ${test_name} COMMAND ${test_name})
        # Tests share testdata/* paths; keep them serial even under ctest -j.
        set_tests_properties(${test_name} PROPERTIES RUN_SERIAL TRUE)
    endif()
endforeach()

if(TARGET scenario_eval)
    add_test(
        NAME scenario_eval_test
        COMMAND ${CMAKE_COMMAND}
            -DSCENARIO_EVAL=$<TARGET_FILE:scenario_eval>
            -DSCENARIO_DIR=${CMAKE_SOURCE_DIR}/testdata/scenarios
            -DWORKDIR=${CMAKE_BINARY_DIR}/testdata/scenario_eval
            -DREPORT=${CMAKE_BINARY_DIR}/testdata/scenario_eval/report.json
            -P ${CMAKE_SOURCE_DIR}/tests/run_scenario_eval.cmake
    )
    set_tests_properties(scenario_eval_test PROPERTIES RUN_SERIAL TRUE)
endif()

# Extracted original sources are kept for later stages.
# They are not part of the default MVP build yet.
add_library(legacy_extract OBJECT EXCLUDE_FROM_ALL
    src/EnhancedDialogueAI.cpp
)
target_include_directories(legacy_extract PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(legacy_extract PRIVATE platform)
