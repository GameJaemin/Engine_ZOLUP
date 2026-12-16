#include "Animation/Sequence.h"

#include <utility>

Sequence::Sequence(std::string newName, std::string newPath, SequenceData newData)
	: Asset(std::move(newName), std::move(newPath)), data(std::move(newData))
{
}
