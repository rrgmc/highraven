# The notices of the collectors, as notifications of this computer (docs/design.md,
# "Notifications"). Only the UI shows them. No Qt Gui.
highraven_add_library(highraven_notices
    Log.cpp Log.h
    NoticeClaim.cpp NoticeClaim.h
    NoticePresenter.cpp NoticePresenter.h
    NoticeSounds.cpp NoticeSounds.h
    NoticeState.cpp NoticeState.h
    NoticeStream.cpp NoticeStream.h
    Notices.cpp Notices.h
    ShownNotice.cpp ShownNotice.h)
target_link_libraries(highraven_notices PUBLIC
    highraven_paired highraven_platform_core highraven_platform_notify highraven_protocol
    highraven_secure Qt6::Core Qt6::Network)
