#include "GameStatePlaying.h"
#include "Application.h"
#include "Game.h"
#include "Text.h"
#include "BlockFactory.h"
#include <assert.h>
#include <sstream>
#include <random>
#include <chrono>
#include <algorithm> 
#include <fstream>
#include <string>

namespace ArkanoidGame
{
	void GameStatePlayingData::Init()
	{	
		assert(font.loadFromFile(SETTINGS.FONTS_PATH + "Roboto-Regular.ttf"));
		assert(eatAppleSoundBuffer.loadFromFile(SETTINGS.SOUNDS_PATH + "AppleEat.wav"));
		assert(gameOverSoundBuffer.loadFromFile(SETTINGS.SOUNDS_PATH + "Death.wav"));
		assert(gameWinSoundBuffer.loadFromFile(SETTINGS.SOUNDS_PATH + "WinSound.wav"));
		Platform::LoadTexture();
		Ball::LoadTexture();
		Block::LoadTexture();
		Bonus::LoadTexture();

		gameObjects.emplace_back(std::make_shared<Platform>());
		gameObjects.emplace_back(std::make_shared<Ball>());

		for (auto&& object : gameObjects)
		{
			object->Init();
		}

		factories.emplace(ObjectType::Simple, std::make_unique<SimpleBlockFactory>());
		factories.emplace(ObjectType::ThreeHit, std::make_unique<ThreeHitBlockFactory>());
		factories.emplace(ObjectType::Glass, std::make_unique<GlassBlockFactory>());

		CreatBlocks();

		background.setSize(sf::Vector2f(static_cast<float>(SETTINGS.SCREEN_WIDTH), static_cast<float>(SETTINGS.SCREEN_HEGHT)));
		background.setPosition(0.f, 0.f);
		background.setFillColor(sf::Color(0, 200, 0));

		eatAppleSound.setBuffer(eatAppleSoundBuffer);
		gameOverSound.setBuffer(gameOverSoundBuffer);
		gameWinSound.setBuffer(gameWinSoundBuffer);

		scoreStrategy = std::make_unique<SimpleScoreStrategy>();
	}

	void GameStatePlayingData::HandleWindowEvent(const sf::Event& event)
	{
		if (event.type == sf::Event::KeyPressed)
		{
			if (event.key.code == sf::Keyboard::Escape)
			{
				Application::Instance().GetGame().PushGameState(GameStateType::ExitDialog, false);
			}
			else if (event.key.code == sf::Keyboard::F5)
			{
				Save();
			}
			else if (event.key.code == sf::Keyboard::F9)
			{
				Load();
			}
		}
	}

	void GameStatePlayingData::Update(float timeDelta)
	{
		auto platform = std::dynamic_pointer_cast<Platform>(gameObjects[0]);
		auto ball = std::dynamic_pointer_cast<Ball>(gameObjects[1]);
		
		bool isGameFinished = false;

		if (sf::Keyboard::isKeyPressed(sf::Keyboard::Right))
		{
			platform->SetDirection(PlatformDirection::Right);
			platform->Update(timeDelta);
			if (!isGameStart)
			{
				ball->SetDirection(PlatformDirection::Right);
				ball->SetSpeedVector(Ball::GetBallDirectionVector(PlatformDirection::Right));
				ball->Update(timeDelta);
			}
		}
		else if (sf::Keyboard::isKeyPressed(sf::Keyboard::Left))
		{
			platform->SetDirection(PlatformDirection::Left);
			platform->Update(timeDelta);
			if (!isGameStart)
			{
				ball->SetDirection(PlatformDirection::Left);
				ball->SetSpeedVector(Ball::GetBallDirectionVector(PlatformDirection::Left));
				ball->Update(timeDelta);
			}
		}
		else if (sf::Keyboard::isKeyPressed(sf::Keyboard::Space))
		{
			if (!isGameStart)
			{
				isGameStart = true;
				ball->SetSpeedVector(sf::Vector2f{ 200.f, -200.f });
				ball->speed = SETTINGS.BALL_SPEED;
			}
		}

		if (isGameStart)
		{
			ball->Update(timeDelta);
			platform->UpdateEffect(timeDelta);

			sf::Vector2f ballVec = ball->GetSpeedVector();

			sf::Vector2f ballPos = ball->GetPosition();

			if (ball->GetPosition().x <= 0 || ball->GetPosition().x >= SETTINGS.SCREEN_WIDTH)
			{
				ball->SetSpeedVector(sf::Vector2f{ -ballVec.x, ballVec.y });
			}
			else if (ball->GetPosition().y <= 0)
			{
				ball->SetSpeedVector(sf::Vector2f{ ballVec.x, -ballVec.y });
			}
			else if (ball->GetPosition().y >= SETTINGS.SCREEN_HEGHT)
			{
				isGameFinished = true;
			}
			else
			{
				platform->CheckCollision(ball);

				for (auto& obj : gameObjects)
				{
					auto block = std::dynamic_pointer_cast<Block>(obj);
					if (block && block->CheckCollision(ball))
					{
						if (rand() % 100 < 70 && block->GetHitCount() == 0)
						{
							CreateBonus(obj->GetPosition());
						}

						if (block->GetHitCount() == 0)
						{
							totalScore += scoreStrategy->Calculate(block->GetType());
						}

						gameObjects.erase(
							std::remove_if(gameObjects.begin(), gameObjects.end(),
								[](const auto& obj) {
									auto block = std::dynamic_pointer_cast<Block>(obj);
									return block && block->GetHitCount() == 0;
								}),
							gameObjects.end()
						);
						break;
					}
				}

				for (int i = 0; i < bonuses.size(); i++)
				{
					bonuses[i]->Update(timeDelta);
					if (bonuses[i]->CheckCollision(platform))
					{
						bonuses[i]->ApplyEffect(*platform, *ball);
						bonuses.erase(bonuses.begin() + i);
						i--;
					}
					else if (bonuses[i]->GetPosition().y > SETTINGS.SCREEN_HEGHT)
					{
						bonuses.erase(bonuses.begin() + i);
						i--;
					}
				}
			}
		}
		
		auto& game = Application::Instance().GetGame();
		game.recordsTable[SETTINGS.PLAYER_NAME] = std::max(game.recordsTable[SETTINGS.PLAYER_NAME], totalScore);
		if (isGameFinished) 
		{
			gameOverSound.play();
			isGameStart = false;
			game.PushGameState(GameStateType::GameOver, false);
		}
		else if (gameObjects.size() == 2)
		{
			gameWinSound.play();
			isGameStart = false;
			game.PushGameState(GameStateType::GameWin, false);
		}
	}

	void GameStatePlayingData::Draw(sf::RenderWindow& window)
	{
		window.draw(background);
		
		for (auto&& object : gameObjects)
		{
			object->Draw(window);
		}

		for (auto& bons : bonuses)
		{
			bons->Draw(window);
		}
	}

	void GameStatePlayingData::CreatBlocks()
	{
		const auto& level = levelloader.GetLevel(1);
		for (const auto& blockData : level.m_blocks)
		{
			sf::Vector2i blockPos = blockData.first;

			sf::Vector2f position{ SETTINGS.PLATFORM_WIDTH / 2.f + SETTINGS.PLATFORM_WIDTH * blockPos.x,
					SETTINGS.PLATFORM_HIGHT / 2 + SETTINGS.PLATFORM_HIGHT * (blockPos.y - 1) };

			gameObjects.emplace_back(factories.at(blockData.second)->CreateBlock(position));
			
		}
	}

	void GameStatePlayingData::CreateBonus(sf::Vector2f bonusPos)
	{
		std::vector<BonusType> types = 
		{
			BonusType::FastPlatform,
			BonusType::BigPlatform,
			BonusType::SlowBall
		};

		int index = rand() % types.size();
		BonusType randomType = types[index];

		std::shared_ptr<Bonus> bonus;

		randomType = BonusType::BigPlatform;

		switch (randomType) {
		case BonusType::FastPlatform:
			bonus = std::make_shared<BonusFastPlatform>();
			break;
		case BonusType::BigPlatform:
			bonus = std::make_shared<BonusBigPlatform>();
			break;
		case BonusType::SlowBall:
			bonus = std::make_shared<BonusSlowBallSpeed>();
			break;
		}

		bonus->Init();
		bonus->SetPosition(bonusPos);
		bonuses.push_back(bonus);
	}

	void GameStatePlayingData::Save()
	{
		std::ofstream file("save.dat");

		auto ball = std::dynamic_pointer_cast<Ball>(gameObjects[1]);
		BallSaveData ballData{
			ball->GetSaveData()
		};

		file << "<Ball>" << std::endl;
		file << ballData.position.x << " " << ballData.position.y << std::endl;
		file << static_cast<int>(ballData.direction) << std::endl;
		file << ballData.speedVector.x << " " << ballData.speedVector.y << std::endl;
		file << ballData.speedMultiplier << std::endl;
		file << ballData.speedMultiplierTimer << std::endl;
		file << ballData.speedMultiplierDuration << std::endl;
		file << "</Ball>" << std::endl;

		auto platform = std::dynamic_pointer_cast<Platform>(gameObjects[0]);
		PlatformSaveData platformData{
			platform->GetSaveData()
		};

		file << "<Platform>" << std::endl;
		file << platformData.position.x << " " << platformData.position.y << std::endl;
		file << platformData.speedMultiplier << std::endl;
		file << platformData.speedMultiplierTimer << std::endl;
		file << platformData.speedMultiplierDuration << std::endl;
		file << platformData.sizeMultiplier << std::endl;
		file << platformData.sizeMultiplierTimer << std::endl;
		file << platformData.sizeMultiplierDuration << std::endl;
		file << (platformData.sizeEffectSet ? 1 : 0) << std::endl;
		file << "</Platform>" << std::endl;

		file << "<Score>" << std::endl;
		file << totalScore << std::endl;
		file << (isGameStart ? 1 : 0) << std::endl;
		file << "</Score>" << std::endl;

		std::vector<BlockSaveData> blocksData;

		for (int i = 2; i < gameObjects.size(); i++)
		{
			auto block = std::dynamic_pointer_cast<Block>(gameObjects[i]);
			blocksData.push_back({ block->GetPosition(), block->GetType(), block->GetHitCount() });
		}

		file << "<Blocks>" << std::endl;
		file << blocksData.size() << std::endl;
		for (const auto& block : blocksData) 
		{
			file << block.position.x << " " << block.position.y << " "
				<< static_cast<int>(block.type) << " " << block.hitCount << std::endl;
		}
		file << "</Blocks>" << std::endl;

		std::vector<BonusSaveData> bonusesData;

		for (int i = 0; i < bonuses.size(); i++)
		{
			auto bonus = std::dynamic_pointer_cast<Bonus>(bonuses[i]);
			bonusesData.push_back({ bonus->GetPosition(), bonus->GetBonusType() });
		}

		file << "<Bonuses>" << std::endl;
		file << bonusesData.size() << std::endl;
		for (const auto& bonus : bonusesData) 
		{
			file << bonus.position.x << " " << bonus.position.y << " "
				<< static_cast<int>(bonus.type) << std::endl;
		}
		file << "</Bonuses>" << std::endl;

		file.close();

	}

	void GameStatePlayingData::Load()
	{
		std::ifstream file("save.dat");
		if (!file.is_open()) 
		{
			return;
		}

		std::string name;

		auto ball = std::dynamic_pointer_cast<Ball>(gameObjects[1]);

		BallSaveData ballData;
		file >> name;
		file >> ballData.position.x >> ballData.position.y;
		int dir;
		file >> dir;
		ballData.direction = static_cast<PlatformDirection>(dir);
		file >> ballData.speedVector.x >> ballData.speedVector.y;
		file >> ballData.speedMultiplier;
		file >> ballData.speedMultiplierTimer;
		file >> ballData.speedMultiplierDuration;
		file >> name;

		ball->LoadData(ballData);

		auto platform = std::dynamic_pointer_cast<Platform>(gameObjects[0]);

		PlatformSaveData platformData;
		file >> name;  
		file >> platformData.position.x >> platformData.position.y;
		file >> platformData.speedMultiplier;
		file >> platformData.speedMultiplierTimer;
		file >> platformData.speedMultiplierDuration;
		file >> platformData.sizeMultiplier;
		file >> platformData.sizeMultiplierTimer;
		file >> platformData.sizeMultiplierDuration;
		int sizeEffect;
		file >> sizeEffect;
		platformData.sizeEffectSet = (sizeEffect != 0);
		file >> name;  

		platform->LoadData(platformData);

		GameSaveData gameSaveData;
		file >> name;  
		file >> gameSaveData.playerScore;
		file >> gameSaveData.isGameStart;
		file >> name;  

		totalScore = gameSaveData.playerScore;
		isGameStart = (gameSaveData.isGameStart != 0);;

		gameObjects.clear();
		gameObjects.push_back(platform);
		gameObjects.push_back(ball);

		std::vector<BlockSaveData> blocksData;
		file >> name;
		int blockCount;
		file >> blockCount;
		for (int i = 0; i < blockCount; ++i)
		{
			BlockSaveData block;
			int type;
			file >> block.position.x >> block.position.y >> type >> block.hitCount;
			block.type = static_cast<ObjectType>(type);
			blocksData.push_back(block);
		}
		file >> name;

		for (const auto& objData : blocksData)
		{
			std::shared_ptr<GameObject> obj;

			switch (objData.type)
			{
			case ObjectType::Simple:
				obj = std::make_shared<Block>(objData.position);
				break;
			case ObjectType::Glass:
				obj = std::make_shared<GlassBlock>(objData.position);
				break;
			case ObjectType::ThreeHit:
				obj = std::make_shared<DurableBlock>(objData.position);
				break;
			default:
				break;
			}

			auto block = std::dynamic_pointer_cast<Block>(obj);
			if (block)
			{
				block->SetHitCount(objData.hitCount);
			}

			gameObjects.push_back(obj);
		}

		std::vector<BonusSaveData> bonusesData;
		file >> name;  
		int bonusCount;
		file >> bonusCount;
		for (int i = 0; i < bonusCount; ++i) 
		{
			BonusSaveData bonus;
			int type;
			file >> bonus.position.x >> bonus.position.y >> type;
			bonus.type = static_cast<BonusType>(type);
			bonusesData.push_back(bonus);
		}
		file >> name; 

		bonuses.clear();

		for (const auto& objData : bonusesData)
		{
			std::shared_ptr<Bonus> obj;

			switch (objData.type)
			{
			case BonusType::FastPlatform:
				obj = std::make_shared<BonusFastPlatform>();
				break;
			case BonusType::BigPlatform:
				obj = std::make_shared<BonusBigPlatform>();
				break;
			case BonusType::SlowBall:
				obj = std::make_shared<BonusSlowBallSpeed>();
				break;
			default:
				break;
			}

			obj->Init();
			obj->SetPosition(objData.position);
			bonuses.push_back(obj);
		}

		file.close();
	}
}
