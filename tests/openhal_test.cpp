// openhal: the conformance check holds a source and a granter that keep the specification, and
// refuses each that breaks a clause -- each clause has a source that breaks it, so a check that
// holds nothing cannot pass.
import std;
import boost.ut;
import openhal;
import openhal.conformance;

using namespace boost::ut;
using openhal::Device;
using openhal::Kind;
using openhal::Listing;

namespace {

// A source with a fixed answer per kind; `flip' changes the ids between calls.
struct Fixed {
    std::map<Kind, Listing> answers;
    mutable int calls { 0 };
    bool flip { false };
    std::string label { "fixed" };
    std::string_view name() const { return label; }
    Listing list(Kind k) const {
        ++calls;
        auto it = answers.find(k);
        if (it == answers.end()) return std::vector<Device>{};
        if (flip && it->second)
            if (auto copy = *it->second; !copy.empty()) {
                copy.front().id += std::to_string(calls);
                return copy;
            }
        return it->second;
    }
};

// A granter that answers as told: whole, with a right dropped, or unavailable with or without a reason.
struct Told {
    enum class How { whole, partial, reasoned, silent } how { How::whole };
    openhal::Granted grant(const openhal::GrantRequest& r) {
        switch (how) {
        case How::whole: return openhal::Grant{r, {"/dev/dri/renderD128"}};
        case How::partial: {
            auto less = r;
            if (!less.rights.empty()) less.rights.pop_back();
            return openhal::Grant{less, {}};
        }
        case How::reasoned: return std::unexpected(openhal::Unavailable{"no render node on this host"});
        case How::silent: return std::unexpected(openhal::Unavailable{""});
        }
        return std::unexpected(openhal::Unavailable{"unreachable"});
    }
};

bool failed(const openhal::conformance::Report& r, std::string_view clause) {
    return std::ranges::any_of(r.failed, [&](const std::string& f) { return f.starts_with(clause); });
}

static_assert(openhal::Source<Fixed>);
static_assert(!openhal::Source<int>);
static_assert(openhal::Granter<Told>);
static_assert(!openhal::Granter<Fixed>);

}  // namespace

int main() {
    namespace c = openhal::conformance;
    const Device gpu{Kind::Gpu, "pci:0000:01:00.0", "A GPU", "nvidia", {}};

    "a source that keeps the specification holds every clause"_test = [&] {
        Fixed good;
        good.answers[Kind::Gpu] = std::vector<Device>{gpu};
        good.answers[Kind::Input] = std::unexpected(openhal::Unreadable{"not here"});
        expect(c::check(good).ok());
    };
    "the check refuses each broken clause of a source (section 4)"_test = [&] {
        Fixed nameless;
        nameless.label.clear();
        expect(failed(c::check(nameless), "4.1"));
        Fixed silent;
        silent.answers[Kind::Display] = std::unexpected(openhal::Unreadable{""});
        expect(failed(c::check(silent), "4.2"));
        Fixed wrong_kind;
        wrong_kind.answers[Kind::Display] = std::vector<Device>{gpu};
        expect(failed(c::check(wrong_kind), "4.3"));
        Fixed anonymous;
        anonymous.answers[Kind::Gpu] = std::vector<Device>{Device{Kind::Gpu, "", "", {}, {}}};
        expect(failed(c::check(anonymous), "4.4"));
        Fixed twice;
        twice.answers[Kind::Gpu] = std::vector<Device>{gpu, gpu};
        expect(failed(c::check(twice), "4.5"));
        Fixed unstable;
        unstable.answers[Kind::Gpu] = std::vector<Device>{gpu};
        unstable.flip = true;
        expect(failed(c::check(unstable), "4.6"));
    };
    "a grant is whole, or unavailable with its reason (section 12.2)"_test = [] {
        const std::vector<openhal::GrantRequest> asked{
            {Kind::Gpu, "pci:0000:01:00.0", "sandbox:dev", {"render", "compute"}},
        };
        Told whole;
        expect(c::check_grants(whole, asked).ok());
        Told reasoned{Told::How::reasoned};
        expect(c::check_grants(reasoned, asked).ok());
        Told partial{Told::How::partial};
        expect(failed(c::check_grants(partial, asked), "12.2"));
        Told silent{Told::How::silent};
        expect(failed(c::check_grants(silent, asked), "12.2"));
    };
}
