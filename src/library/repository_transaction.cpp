/**
 * @file
 * @brief Owner-thread repository transactions with complete rollback.
 * @author Roman Glaz
 * @copyright (c) 2026, <vokerlee@gmail.com>
 *
 * Wiola is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Wiola is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Wiola. If not, see <http://www.gnu.org/licenses/>.
 */

#include "repository_transaction.hpp"
#include "transactional_repository.hpp"

#include <stdexcept>
#include <utility>

namespace wiola::library {

RepositoryTransaction::RepositoryTransaction(TransactionalRepository& repository, Persist persist,
    CommitPriority priority)
{
    if (!persist)
        throw std::invalid_argument{"a transaction requires an explicit persistence policy"};

    backend_ = repository.begin_edit(std::move(persist), priority);

    if (!backend_)
        throw std::logic_error{"a repository must supply an edit implementation"};
}

} // namespace wiola::library
