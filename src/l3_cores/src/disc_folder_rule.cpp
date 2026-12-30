// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/disc_folder_rule.h"

#include <string>

#include "infra/path_parts.h"
#include "svc/disc/disc_name.h"
#include "svc/file.h"
#include "svc/games_home.h"
#include "svc/vfs.h"

namespace mister::cores {

bool DiscFolderRule::same_folder(
    const svc::Vfs& vfs,
    std::string_view last_dir,
    std::string_view image
) {
    return !last_dir.empty()
        && svc::one_spelling(infra::dir_or_empty(image), vfs) == svc::one_spelling(last_dir, vfs);
}

bool DiscFolderRule::in_tree(
    const svc::Vfs& vfs,
    std::string_view last_dir,
    std::string_view image
) {
    return !image.empty()
        && !last_dir.empty()
        && svc::one_spelling(image, vfs).starts_with(svc::one_spelling(last_dir, vfs));
}

bool DiscFolderRule::one_game(
    const svc::Vfs& vfs,
    std::string_view running,
    std::string_view picked
) {
    return svc::disc::one_game_by_name(
        svc::one_spelling(running, vfs),
        svc::one_spelling(picked, vfs)
    );
}

bool DiscFolderRule::declined(const svc::Vfs& vfs, std::string_view dir) {
    std::string probe{dir};
    probe += "/noreset.txt";
    return vfs.open(probe, svc::OpenMode::Read).has_value();
}

bool DiscFolderRule::asks(
    const svc::Vfs& vfs,
    std::string_view running,
    std::string_view picked
) const {
    bool stays = false;
    switch (reach) {
        case Reach::Folder:
            stays = same_folder(vfs, infra::dir_or_empty(running), picked);
            break;
        case Reach::Tree:
            stays = in_tree(vfs, infra::dir_or_self(running), picked);
            break;
    }
    return stays && !one_game(vfs, running, picked) && !declined(vfs, infra::dir_or_self(picked));
}

}
