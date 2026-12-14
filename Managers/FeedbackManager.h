#pragma once
#include <iostream>
#include <string>
#include <vector>
#include "../DataStructures/DoublyLinkedList.h"
#include "../Models/Feedback.h"

enum class ResolveResult { OK, NOT_FOUND, ALREADY_RESOLVED };

class FeedbackManager {
public:
    static constexpr std::size_t MAX_TEXT_LENGTH = 300;

private:
    DoublyLinkedList<Complaint> complaints;   // oldest first
    DoublyLinkedList<Review> reviews;         // oldest first
    int nextComplaintId;
    int nextReviewId;

    // Make free text safe to store: '|' and line breaks become spaces, the ends are trimmed,
    // and it is cut to MAX_TEXT_LENGTH bytes without splitting a UTF-8 character.
    static std::string tidy(const std::string& text) {
        std::string out = text;
        for (char& c : out) {
            if (c == '|' || c == '\n' || c == '\r' || c == '\t') c = ' ';
        }
        std::size_t first = out.find_first_not_of(' ');
        if (first == std::string::npos) return "";
        std::size_t last = out.find_last_not_of(' ');
        out = out.substr(first, last - first + 1);
        if (out.size() > MAX_TEXT_LENGTH) {
            std::size_t cut = MAX_TEXT_LENGTH;
            while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) cut--;
            out.resize(cut);
            while (!out.empty() && out.back() == ' ') out.pop_back();
        }
        return out;
    }

    Complaint* findComplaint(int id) {
        Complaint* found = nullptr;
        complaints.forEach([&](Complaint& c) { if (c.id == id) found = &c; });
        return found;
    }

public:
    FeedbackManager() : nextComplaintId(1), nextReviewId(1) {}

    FeedbackManager(const FeedbackManager&) = delete;
    FeedbackManager& operator=(const FeedbackManager&) = delete;

    // ---------- complaints ----------

    // returns the new complaint id, or -1 if the text is empty or the order number is negative
    int addComplaint(const std::string& customer, int orderId, const std::string& text) {
        std::string message = tidy(text);
        if (customer.empty() || message.empty() || orderId < 0) return -1;
        int id = nextComplaintId++;
        complaints.pushBack(Complaint(id, customer, orderId, message));
        return id;
    }

    ResolveResult resolveComplaint(int id, const std::string& reply) {
        Complaint* c = findComplaint(id);
        if (c == nullptr) return ResolveResult::NOT_FOUND;
        if (c->resolved) return ResolveResult::ALREADY_RESOLVED;
        c->resolved = true;
        c->resolution = tidy(reply);
        return ResolveResult::OK;
    }

    std::vector<Complaint> allComplaints() {
        std::vector<Complaint> result;
        complaints.forEach([&](Complaint& c) { result.push_back(c); });
        return result;
    }

    std::vector<Complaint> complaintsOf(const std::string& customer) {
        std::vector<Complaint> result;
        complaints.forEach([&](Complaint& c) { if (c.customer == customer) result.push_back(c); });
        return result;
    }

    int openComplaintCount() {
        int open = 0;
        complaints.forEach([&](Complaint& c) { if (!c.resolved) open++; });
        return open;
    }

    int complaintCount() const { return complaints.size(); }

    // ---------- reviews ----------

    // returns the new review id, or -1 if the rating is not from 1 to 5 (the comment may be empty)
    int addReview(const std::string& customer, int rating, const std::string& comment) {
        if (customer.empty() || rating < 1 || rating > 5) return -1;
        int id = nextReviewId++;
        reviews.pushBack(Review(id, customer, rating, tidy(comment)));
        return id;
    }

    std::vector<Review> allReviews() {
        std::vector<Review> result;
        reviews.forEach([&](Review& r) { result.push_back(r); });
        return result;
    }

    int reviewCount() const { return reviews.size(); }

    // average stars, or 0 if there are no reviews yet
    double averageRating() {
        if (reviews.size() == 0) return 0.0;
        long long sum = 0;
        reviews.forEach([&](Review& r) { sum += r.rating; });
        return static_cast<double>(sum) / reviews.size();
    }

    // ---------- for saving and loading ----------

    int nextComplaintIdValue() const { return nextComplaintId; }
    int nextReviewIdValue() const { return nextReviewId; }

    bool loadComplaint(const Complaint& c) {
        if (c.id < 1 || c.customer.empty() || c.orderId < 0 || c.text.empty()) return false;
        if (findComplaint(c.id) != nullptr) return false;
        complaints.pushBack(c);
        if (c.id >= nextComplaintId) nextComplaintId = c.id + 1;
        return true;
    }

    bool loadReview(const Review& r) {
        if (r.id < 1 || r.customer.empty() || r.rating < 1 || r.rating > 5) return false;
        bool used = false;
        reviews.forEach([&](Review& other) { if (other.id == r.id) used = true; });
        if (used) return false;
        reviews.pushBack(r);
        if (r.id >= nextReviewId) nextReviewId = r.id + 1;
        return true;
    }

    void reserveIds(int nextComplaint, int nextReview) {
        if (nextComplaint > nextComplaintId) nextComplaintId = nextComplaint;
        if (nextReview > nextReviewId) nextReviewId = nextReview;
    }
};
