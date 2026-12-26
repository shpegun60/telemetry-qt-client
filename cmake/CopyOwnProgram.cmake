# cmake -DLIST=<file> -DTO=<folder> -P CopyOwnProgram.cmake: the files of the list, "from|path" on
# each line, into the folder under their paths, and nothing else in it (OwnProgram.cmake).
file(STRINGS "${LIST}" entries)
file(REMOVE_RECURSE "${TO}")
foreach(entry IN LISTS entries)
    string(REPLACE "|" ";" parts "${entry}")
    list(GET parts 0 from)
    list(GET parts 1 path)
    cmake_path(GET path PARENT_PATH folder)
    file(COPY "${from}/${path}" DESTINATION "${TO}/${folder}")
endforeach()
