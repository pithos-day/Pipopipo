# 外部ライブラリはコミットとハッシュを固定し、アーカイブで取得する (履歴の clone を避ける)
include(FetchContent)

function(pipopipo_declare name repository commit sha256)
  FetchContent_Declare(
    ${name}
    URL https://github.com/${repository}/archive/${commit}.tar.gz
    URL_HASH SHA256=${sha256}
    SYSTEM)
endfunction()

# 9.0.7
pipopipo_declare(JUCE juce-framework/JUCE ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a
                 3c9aff1431b167a504db8d1723a535eb6a8179058505eaa619f6043a715a3235)
# v3.12.0
pipopipo_declare(nlohmann_json nlohmann/json 55f93686c01528224f448c19128836e7df245f72
                 67f4cdd9ca930c9c1e130af4a437c7fc98fab77a2846fc2d2a14b4943831f8ef)
# v2.7.2
pipopipo_declare(CLI11 CLIUtils/CLI11 cbd58a3696887b34c70949aef21a71735a0c2ad5
                 729e78cdd45a84aacd665c07566749487e2a9b86116cf059b8d513444d4ea1be)
FetchContent_MakeAvailable(JUCE nlohmann_json CLI11)

if(BUILD_TESTING)
  # v3.16.1
  pipopipo_declare(Catch2 catchorg/Catch2 08092139210881f01a34e60c5f2fd6afa0ea4024
                   c66daf9f31712f673ebdffb074c90b5d7e61ea50adc6a1d2db95e798af027940)
  FetchContent_MakeAvailable(Catch2)
  list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
endif()
