# Run by FetchContent inside whisper.cpp's folder, right after it is downloaded.
#
# When a graphics card runs out of memory, whisper.cpp and ggml ignore the refusal in two
# places and carry on. That ends the whole program: for a plugin, the DAW and unsaved work.
# With these changes they report it, and LyricScribe uses the processor instead.
# Drop each one if a newer whisper.cpp checks it itself.

# Replaces the first `before` that follows `function` in `file`.
function(patch file function before after)
    file(READ ${file} code)
    string(FIND "${code}" "${function}" start)
    if (start GREATER -1)
        string(SUBSTRING "${code}" ${start} -1 rest)
        string(FIND "${rest}" "${after}" done)
        string(FIND "${rest}" "${before}" at)
    endif()

    if (start LESS 0 OR (at LESS 0 AND done LESS 0))
        message(FATAL_ERROR "patch-whisper.cmake no longer fits this version of whisper.cpp: check '${function}' in ${file}.")
    endif()

    if (done LESS 0)
        string(LENGTH "${before}" length)
        math(EXPR at "${start} + ${at}")
        math(EXPR end "${at} + ${length}")
        string(SUBSTRING "${code}" 0 ${at} head)
        string(SUBSTRING "${code}" ${end} -1 tail)
        file(WRITE ${file} "${head}${after}${tail}")
    endif()
endfunction()

# Loading the model
set(before [[            WHISPER_LOG_INFO("%s: %12s total size = %8.2f MB\n", __func__, ggml_backend_buffer_name(buf), size_main / 1e6);
        }]])
patch(src/whisper.cpp "static bool whisper_model_load(" "${before}" "${before} else {   // LyricScribe: failed allocation
            WHISPER_LOG_ERROR(\"%s: not enough memory for the model\\n\", __func__);
            return false;
        }")

# The working memory for each step of a transcription
set(before [[        ggml_gallocr_reserve_n(sched->galloc, &sched->graph, sched->node_backend_ids, sched->leaf_backend_ids);
]])
patch(ggml/src/ggml-backend.cpp "static bool ggml_backend_sched_alloc_splits(" "${before}" [[        if (!ggml_gallocr_reserve_n(sched->galloc, &sched->graph, sched->node_backend_ids, sched->leaf_backend_ids)) {
            return false;   // LyricScribe: failed allocation
        }
]])
