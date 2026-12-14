# Recursos do Windows: manifesto, ícone e versão do executável.
get_filename_component(DRAW_WINDOWS_RESOURCES ${CMAKE_CURRENT_LIST_DIR}/../Program/resources/windows ABSOLUTE)

# Manifesto do Windows (caminhos UTF-8 nas APIs estreitas). Vale para o DRAW e para cada teste: sem
# ele, std::ifstream com caminho acentuado falha. MSVC funde o .manifest; MinGW precisa do .rc.
function(draw_add_windows_manifest TARGET_NAME)
    if (MSVC)
        target_sources(${TARGET_NAME} PRIVATE ${DRAW_WINDOWS_RESOURCES}/draw.exe.manifest)
    elseif (WIN32)
        target_sources(${TARGET_NAME} PRIVATE ${DRAW_WINDOWS_RESOURCES}/draw_manifest.rc)
    endif()
endfunction()

# Icone e informacoes de versao (editor, produto, versao) so no DRAW.exe; os testes ficam so com o
# manifesto. Sem eles o Windows mostra um executavel anonimo, e antivirus heuristicos desconfiam.
function(draw_add_windows_app_info TARGET_NAME)
    if (WIN32)
        configure_file(${DRAW_WINDOWS_RESOURCES}/draw_app.rc.in ${CMAKE_CURRENT_BINARY_DIR}/draw_app.rc @ONLY)
        target_sources(${TARGET_NAME} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/draw_app.rc)
    endif()
endfunction()
