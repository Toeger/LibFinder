#pragma once

#include "compile_time_string.h"
#include "type_name.h"
#include "utility.h"

#include <cassert>
#include <optional>

namespace detail::iterable {
	namespace helper {
		template <class Class, class Product>
			requires(not std::is_const_v<Class>)
		[[maybe_unused]] Product generator_producer(void (Class::*)(std::optional<Product> &));

		template <class Class, class Product>
		[[maybe_unused]] Product generator_producer(void (Class::*)(std::optional<Product> &) const);

		template <class Class, class Product>
			requires(not std::is_const_v<Class>)
		[[maybe_unused]] Product generator_producer(std::optional<Product> (Class::*)());

		template <class Class, class Product>
		[[maybe_unused]] Product generator_producer(std::optional<Product> (Class::*)() const);

		template <class Value_type>
		Value_type optional_value_type(const std::optional<Value_type> &);
	} // namespace helper

	template <class Class, auto producer>
	using Product = decltype(helper::generator_producer<std::remove_reference_t<Class>>(producer));

	template <class Class>
	concept has_direct_get_next =
		requires(Class &c) { static_cast<decltype(c.get_next()) (std::remove_reference_t<Class>::*)()>(&std::remove_reference_t<Class>::get_next); };

	template <class Class>
	concept has_direct_assign_next = requires {
		static_cast<void (std::remove_reference_t<Class>::*)(
			std::optional<decltype(helper::generator_producer<std::remove_reference_t<Class>>(&std::remove_reference_t<Class>::assign_next))> &)>(
			&std::remove_reference_t<Class>::assign_next);
	};

	template <class Class>
	concept Iterable_Compatible = has_direct_assign_next<Class> or has_direct_get_next<Class>;

	template <class VT>
	using Optional_value_type = decltype(helper::optional_value_type(std::declval<VT>()));

	template <class T>
	using Val_Ref =
		std::conditional_t<std::is_empty_v<T>, std::remove_reference_t<T>, std::conditional_t<std::is_rvalue_reference_v<T>, std::remove_reference_t<T>, T>>;
} // namespace detail::iterable

struct [[nodiscard]] Iterable {
	template <detail::iterable::Iterable_Compatible State>
	struct Iterable_Iterator {
		using difference_type = int;
		using real_value_type = detail::iterable::Optional_value_type<decltype(static_cast<State *>(nullptr)->get_next())>;
		using value_type = std::remove_reference_t<real_value_type>;
		static_assert(std::is_move_constructible_v<value_type>);
		static_assert(std::is_move_assignable_v<value_type &>);

		Iterable_Iterator(State &s)
			: state{&s} {
			store_next_product();
		}

		Iterable_Iterator &operator++() {
			store_next_product();
			return *this;
		}

		Iterable_Iterator operator++(int) {
			Iterable_Iterator result{*state};
			result.product = std::move(product);
			store_next_product();
			return result;
		}

		real_value_type &&operator*() const {
			assert(product.has_value());
			return static_cast<real_value_type &&>(*product);
		}

		friend bool operator==(const Iterable_Iterator &it, std::default_sentinel_t) {
			return not it.product.has_value();
		}
		friend bool operator==(std::default_sentinel_t, const Iterable_Iterator &it) {
			return not it.product.has_value();
		}
		friend bool operator!=(const Iterable_Iterator &it, std::default_sentinel_t) {
			return it.product.has_value();
		}
		friend bool operator!=(std::default_sentinel_t, const Iterable_Iterator &it) {
			return it.product.has_value();
		}

		private:
		void store_next_product() {
			state->assign_next(product);
		}

		mutable std::optional<real_value_type> product = std::nullopt;
		State *state;
	};

	template <detail::iterable::Iterable_Compatible Generator>
	auto begin(this Generator &&self) {
		return Iterable_Iterator<std::remove_reference_t<Generator>>{self};
	}

	static std::default_sentinel_t end() {
		return {};
	}

	template <class Container>
	operator Container(this detail::iterable::Iterable_Compatible auto &&self)
		requires(std::constructible_from<Container, std::from_range_t, decltype(self)>)
	{
		return {std::from_range, self};
	}

	template <detail::iterable::has_direct_get_next Generator>
	void assign_next(this Generator &&self, std::optional<detail::iterable::Product<Generator, &std::remove_reference_t<Generator>::get_next>> &next) {
		next = self.get_next();
	}

	template <detail::iterable::has_direct_assign_next Generator,
			  class Opt = std::optional<detail::iterable::Product<Generator, &std::remove_reference_t<Generator>::assign_next>>>
	Opt get_next(this Generator &&self) {
		Opt next;
		self.assign_next(next);
		return next;
	}
};

template <class Transformer, class Source>
struct Transformed : Iterable {
	auto get_next() {
		if (auto next = source->get_next(); next.has_value()) {
			return std::optional{(*transformer)(std::move(*next))};
		} else {
			return std::optional<decltype((*transformer)(std::move(*next)))>{};
		}
	}
	Transformer *transformer;
	Source *source;
};

template <std::derived_from<Iterable> Source, class Function>
auto operator|(Source &&source, Function &&f)
	requires(not std::is_same_v<std::remove_cvref_t<Source>, Iterable> and
			 std::is_invocable_v<decltype(f), detail::iterable::Optional_value_type<decltype(source.get_next())> &&> and
			 not std::is_void_v<std::invoke_result_t<decltype(f), detail::iterable::Optional_value_type<decltype(source.get_next())> &&>> and
			 not std::derived_from<std::invoke_result_t<decltype(f), detail::iterable::Optional_value_type<decltype(source.get_next())> &&>, Iterable>)
{
	return Transformed{.transformer = &f, .source = &source};
}

template <detail::iterable::Iterable_Compatible Source>
struct Limit : Iterable {
	void assign_next(decltype(std::declval<Source>().get_next()) &next) {
		if (limit) {
			limit--;
			elements.assign_next(next);
		} else {
			next = std::nullopt;
		}
	}
	std::size_t limit;
	Source elements;
};

template <class Container>
concept is_iterable = requires(Container &container) {
	container.begin();
	container.end();
	typename std::iterator_traits<decltype(container.begin())>::value_type;
};

template <is_iterable Source>
struct Make_Iterable : Iterable {
	void assign_next(std::optional<decltype(*std::declval<Source &>().begin())> &result) {
		if (iterator == source.end()) {
			result = std::nullopt;
			return;
		}
		result = *iterator;
		++iterator;
	}

	Source source;
	decltype(source.begin()) iterator = source.begin();
};

template <is_iterable Source>
Make_Iterable(Source &&) -> Make_Iterable<detail::iterable::Val_Ref<Source>>;

template <is_iterable Source>
Make_Iterable(Iterable, Source &&) -> Make_Iterable<detail::iterable::Val_Ref<Source>>;

auto make_iterable(is_iterable auto &&source) {
	return Make_Iterable{.source = FWD(source)};
}

template <std::derived_from<Iterable> Source, class Function>
void operator|(Source &&source, Function &&f)
	requires(not std::is_same_v<std::remove_cvref_t<Source>, Iterable> and
			 std::is_invocable_v<decltype(f), detail::iterable::Optional_value_type<decltype(source.get_next())> &&> and
			 std::is_void_v<std::invoke_result_t<decltype(f), detail::iterable::Optional_value_type<decltype(source.get_next())> &&>>)
{
	for (auto &&v : source) {
		f(FWD(v));
	}
}

template <is_iterable Source, class Function>
struct Flattener : Iterable {
	Flattener(Source &source_, Function &&function_)
		requires(is_iterable<decltype(function_(*source_.get_next()))>)
		: source{&source_}
		, function{FWD(function_)} {
		if (auto next = source->get_next(); next.has_value()) {
			subrange = function(*next);
		}
	}

	using Subrange_t = decltype(std::declval<Function &>()(*std::declval<Source &>().get_next()));
	static_assert(std::is_default_constructible_v<Subrange_t>,
				  CTS{} + "Iterable " + type_name<Subrange_t>() + " needs to be default-constructible to express an empty range");
	using Result_t = detail::iterable::Optional_value_type<decltype(std::declval<Subrange_t &>().get_next())>;
	void assign_next(std::optional<Result_t> &next) {
		subrange.assign_next(next);
		if (not next.has_value()) {
			if (auto sub_next = source->get_next(); sub_next.has_value()) {
				subrange = function(*sub_next);
				assign_next(next);
			}
		}
	}

	Source *source;
	std::decay_t<Function> function;
	Subrange_t subrange;
};

template <std::derived_from<Iterable> Source, class Function>
Flattener<std::remove_reference_t<Source>, std::remove_reference_t<Function>> operator|(Source &&source, Function &&f)
	requires(not std::is_same_v<std::remove_cvref_t<Source>, Iterable> and
			 std::is_invocable_v<decltype(f), detail::iterable::Optional_value_type<decltype(source.get_next())> &&> and
			 std::derived_from<std::invoke_result_t<decltype(f), detail::iterable::Optional_value_type<decltype(source.get_next())> &&>, Iterable>)
{
	return {source, FWD(f)};
}

template <class Function, class Source>
struct Transform : Iterable {
	Function transformation;
	Source source;

	void assign_next(std::optional<detail::iterable::Val_Ref<decltype(transformation(*source.get_next()))>> &next) {
		auto n = source.get_next();
		if (not n.has_value()) {
			next = std::nullopt;
			return;
		}
		next = transformation(*n);
	}
};

template <class Source, std::invocable<decltype(*std::declval<Source>().get_next())> Function>
Transform(Function &&, Source &&) -> Transform<detail::iterable::Val_Ref<Function>, detail::iterable::Val_Ref<Source>>;

template <class Source, class Return = void>
Transform(Return (*)(decltype(*std::declval<Source>().get_next())), Source &&)
	-> Transform<Return (*)(decltype(*std::declval<Source>().get_next())), detail::iterable::Val_Ref<Source>>;

//TODO: Add fold, skip, filter, unique, with_index, first, second, zip, until
