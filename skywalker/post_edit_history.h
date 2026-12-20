// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "abstract_post_feed_model.h"

namespace Skywalker {

class PostEditHistory
{
public:
    explicit PostEditHistory(AbstractPostFeedModel& postFeedModel);

    void markEditedAltTexts();

private:
    AbstractPostFeedModel& mPostFeedModel;
};

}