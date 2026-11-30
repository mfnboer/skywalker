// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "atmo_rsvp_client.h"
#include "post.h"
#include "presence.h"
#include <deque>

namespace Skywalker {

class AtmoRsvpClient;

class PostHydrator : public Presence
{
public:
    using DoneCb = std::function<void(std::vector<Post>)>;

    void clear();
    void addPost(Post post);
    void setPosts(std::vector<Post> posts);
    void setPosts(std::deque<Post> posts);
    void hydratePosts(const DoneCb& doneCb);

private:
    void hydratePost(const ATProto::ATUri& atUri, Post& post);
    AtmoRsvpClient* atmoRsvpClient();

    std::unique_ptr<AtmoRsvpClient> mAtmoRsvpClient;
    std::vector<Post> mPosts;
    int mProgressCount = 0;
    DoneCb mDoneCb;
};

}
