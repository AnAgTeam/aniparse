/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/html/CompiledSelector.hpp"
#include "aniparse/utility/Format.hpp"

#include <utility>
#include <memory>
#include <lexbor/css/css.h>

namespace aniparse::html {

namespace {

// Lexbor rounds smaller CSS pools up to 64 objects and grows them as needed.
constexpr std::size_t initial_pool_objects = 64;

std::shared_ptr<lxb_css_memory_t> make_selector_pool() {
	auto* memory = lxb_css_memory_create();
	if (memory == nullptr) return {};
	std::shared_ptr<lxb_css_memory_t> pool(memory, [](lxb_css_memory_t* ptr) {
		lxb_css_memory_destroy(ptr, true);
	});
	if (lxb_css_memory_init(memory, initial_pool_objects) != LXB_STATUS_OK) return {};
	return pool;
}

} // namespace

CompiledSelector::CompiledSelector(std::shared_ptr<lxb_css_selector_list_t> list) noexcept
    : list_(std::move(list)) {
}

CompiledSelector::operator bool() const noexcept {
	return list_ != nullptr;
}

lxb_css_selector_list_t* CompiledSelector::get() const noexcept {
	return list_.get();
}

expected<CompiledSelector, SelectorParseError> CompiledSelector::compile(std::string_view selector) {
	SelectorCompiler compiler;
	return compiler.try_compile(selector);
}

SelectorCompiler::SelectorCompiler() : pool_(make_selector_pool()) {
	if (!pool_) return;
	parser_ = lxb_css_parser_create();
	if (parser_ != nullptr && lxb_css_parser_init(parser_, nullptr) != LXB_STATUS_OK) {
		parser_ = lxb_css_parser_destroy(parser_, true);
	}
	if (parser_) lxb_css_parser_memory_set(parser_, pool_.get());
}

SelectorCompiler::SelectorCompiler(SelectorCompiler&& other) noexcept
    : pool_(std::move(other.pool_)), parser_(std::exchange(other.parser_, nullptr)) {
}

SelectorCompiler& SelectorCompiler::operator=(SelectorCompiler&& other) noexcept {
	if (std::addressof(other) != this) {
		if (parser_ != nullptr) {
			lxb_css_parser_destroy(parser_, true);
		}
		pool_ = std::move(other.pool_);
		parser_ = std::exchange(other.parser_, nullptr);
	}
	return *this;
}

SelectorCompiler::~SelectorCompiler() noexcept {
	if (parser_ != nullptr) {
		lxb_css_parser_destroy(parser_, true);
	}
}

CompiledSelector SelectorCompiler::compile(std::string_view selector) {
	expected<CompiledSelector, SelectorParseError> result = try_compile(selector);
	if (!result) {
		throw result.error();
	}
	return std::move(result).value();
}

expected<CompiledSelector, SelectorParseError> SelectorCompiler::try_compile(std::string_view selector) {
	if (!parser_) {
		return unexpected(SelectorParseError("CSS selector compiler is unavailable"));
	}
	auto* list = lxb_css_selectors_parse(parser_,
	    reinterpret_cast<const lxb_char_t*>(selector.data()), selector.size());
	if (!list || parser_->status != LXB_STATUS_OK) {
		return unexpected(SelectorParseError(fmt::format("invalid CSS selector: {}", selector)));
	}
	return CompiledSelector(std::shared_ptr<lxb_css_selector_list_t>(pool_, list));
}

} // namespace aniparse::html
