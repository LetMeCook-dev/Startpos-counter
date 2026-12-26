#include <Geode/Geode.hpp>
#include <Geode/modify/LevelCell.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <unordered_map>

using namespace geode::prelude;

// Counts already worked out this session, by level ID.
static std::unordered_map<int, int> s_counts;

// StartPos is object ID 31. Returns -1 if the data can't be read.
static int countStartPos(std::string data) {
    if (data.empty()) return -1;
    // Compressed level strings are base64 gzip and begin with "H4sI".
    if (data.starts_with("H4sI")) {
        data = cocos2d::ZipUtils::decompressString(data, false, 0);
        if (data.empty()) return -1;
    }

    int count = 0;
    size_t start = 0;
    while (start < data.size()) {
        size_t end = data.find(';', start);
        if (end == std::string::npos) end = data.size();
        std::string_view object(data.data() + start, end - start);
        // Each object is "key,value,key,value..." and key 1 (the ID) comes first.
        if (object.starts_with("1,31,") || object == "1,31") ++count;
        start = end + 1;
    }
    return count;
}

// The server reply looks like "1:id:2:name:...:4:levelString:...#hashes".
static std::string extractLevelString(std::string const& reply) {
    auto body = reply.substr(0, reply.find('#'));
    size_t start = 0;
    bool isKey = true;
    bool wanted = false;
    while (start <= body.size()) {
        size_t end = body.find(':', start);
        if (end == std::string::npos) end = body.size();
        auto part = body.substr(start, end - start);
        if (isKey) wanted = part == "4";
        else if (wanted) return part;
        isKey = !isKey;
        start = end + 1;
    }
    return "";
}

class $modify(StartPosCell, LevelCell) {
    struct Fields {
        async::TaskHolder<web::WebResponse> m_request;
        CCLabelBMFont* m_label = nullptr;
        CCMenuItemSpriteExtra* m_button = nullptr;
    };

    void loadCustomLevelCell() {
        LevelCell::loadCustomLevelCell();
        if (!m_level || !m_mainLayer) return;

        auto label = CCLabelBMFont::create("StartPos: ?", "bigFont.fnt");
        auto button = CCMenuItemSpriteExtra::create(
            label, this, menu_selector(StartPosCell::onCheckStartPos)
        );
        button->setID("startpos-button"_spr);

        auto menu = CCMenu::create();
        menu->setID("startpos-menu"_spr);
        menu->setPosition({0.f, 0.f});
        menu->addChild(button);
        m_mainLayer->addChild(menu, 10);

        m_fields->m_label = label;
        m_fields->m_button = button;

        int id = m_level->m_levelID.value();
        if (auto it = s_counts.find(id); it != s_counts.end()) {
            this->showCount(it->second);
            return;
        }

        // Use the copy on this device if there is one.
        std::string data = m_level->m_levelString;
        if (data.empty() && id > 0) {
            if (auto saved = GameLevelManager::get()->getSavedLevel(id)) {
                data = saved->m_levelString;
            }
        }
        int count = countStartPos(data);
        if (count >= 0) this->showCount(count);
        else this->setText("StartPos: ?");
    }

    void setText(std::string const& text) {
        auto label = m_fields->m_label;
        auto button = m_fields->m_button;
        if (!label || !button) return;

        label->setString(text.c_str());
        label->setScale(m_compactView ? 0.3f : 0.4f);

        // Keep the button's touch area the same size as the text.
        auto size = label->getScaledContentSize();
        button->setContentSize(size);
        label->setPosition({size.width / 2, size.height / 2});

        // Bottom right, under the View button.
        float width = m_mainLayer->getContentWidth();
        if (width <= 0.f) width = 356.f;
        button->setPosition(
            m_compactView ? ccp(width - 110.f, 10.f) : ccp(width - 62.f, 14.f)
        );
    }

    void showCount(int count) {
        this->setText(fmt::format("StartPos: {}", count));
        if (m_fields->m_button) m_fields->m_button->setEnabled(false);
    }

    void onCheckStartPos(CCObject*) {
        if (!m_level || m_fields->m_request.isPending()) return;
        int id = m_level->m_levelID.value();
        if (id <= 0) return;

        this->setText("StartPos: ...");

        web::WebRequest request;
        request.userAgent("");
        request.header("Content-Type", "application/x-www-form-urlencoded");
        request.bodyString(fmt::format("levelID={}&secret=Wmfd2893gb7", id));

        m_fields->m_request.spawn(
            request.post("https://www.boomlings.com/database/downloadGJLevel22.php"),
            [this, id](web::WebResponse response) {
                int count = -1;
                if (response.ok()) {
                    auto reply = response.string().unwrapOr("");
                    count = countStartPos(extractLevelString(reply));
                }
                if (count < 0) {
                    this->setText("StartPos: retry");
                    return;
                }
                s_counts[id] = count;
                this->showCount(count);
            }
        );
    }
};
