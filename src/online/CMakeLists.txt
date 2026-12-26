# OURS: the online room (docs in room.h): the code, the datagrams, the two players' cards and the lockstep of a race over the internet. Over src/core alone: the sockets are the host's (src/host/live/net_link.cpp).
add_library(kamata_online STATIC lockstep.cpp room.cpp room_cards.cpp room_code.cpp stun.cpp typing.cpp)
target_include_directories(kamata_online PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_online PUBLIC kamata_core)
kamata_warnings(kamata_online)
kamata_sanitize(kamata_online)
