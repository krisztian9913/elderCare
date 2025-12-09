let cards = document.querySelectorAll(".card");
let battery_icon = document.getElementById("battery-icon");
let setting = document.querySelector(".card-settings");
let address = document.getElementById("address");
let lat;
let long;

window.addEventListener("DOMContentLoaded", async ()=>{
    const obj = {device_id: "3869"};
    const jsonObj = JSON.stringify(obj);

    await sendMqtt(`getLatestData`, jsonObj, {qos:1});
});


function clickCard(event)
{

    clickedCard = event.currentTarget; 

    let title = clickedCard.querySelector(".title").textContent;

    console.log(title);
    sessionStorage.setItem("selectedName", title);
    sessionStorage.setItem("latitude", lat);
    sessionStorage.setItem("longitude", long);
    window.location.assign("map.html");

}

function clickSettings(event)
{
    console.log("Click settings!");
}

for(let card of cards)
{
    console.log(card);

    let setting = card.querySelector(".status-icon");

    card.addEventListener("mouseover", ()=>{
    battery_icon.src = "res/img/setting.png";

        battery_icon.addEventListener("click", ()=>{
            console.log("Click settings!");
            window.location.assign("settings.html");
        });
    });

    card.addEventListener("mouseout", ()=>{
        battery_icon.src = "res/img/battery.png";
    });

    card.onclick = clickCard;
    setting.onclick = clickSettings;
}

async function sendMqtt(topic, payload, {qos=0, retain=false} = {})
{
    const resp = await fetch("/publish", {
        method: "POST",
        headers: {"Content-Type": "application/json"},
        body: JSON.stringify({topic, payload, qos, retain})
    });

    if(!resp.ok)
    {
        const err = await resp.json().catch(() => ({}));
        throw new Error("Publish failed: " + (err.error || resp.statusText));
    }

    return resp.json();
}

async function sendSetting()
{
    let deviceID = 123;
    try
    {
        await sendMqtt(`device/${deviceID}/cmd`, "Settings", {qos:1});
    }
    catch (e)
    {
        console.error(e);
    }
    
    console.log("Parancs elküldve");
}

if(setting)
{
    setting.onclick = sendSetting;
}



function parseDevicePalyoad(payload)
{
    try
    {
        const obj = JSON.parse(payload);
        return obj;
    }
    catch(e)
    {
        console.error("JSON parse hiba:", e, payload);
        return null;
    }
}

function onIncoming(topic, payload)
{
    console.log(payload.toString());
    const data = parseDevicePalyoad(payload.toString());
    console.log(data);

    if(!data)
    {
        return;
    }

    console.log("device:", data.device_id, "lat:", data.latitude, "lon:", data.longitude);
}

async function reverseGeocodePhoton(lat, lon)
{
    const url = `https://photon.komoot.io/reverse?lat=${lat}&lon=${lon}`;
    const response = await fetch(url);

    if(!response.ok)
    {
        throw new Error(`Photon hiba: ${response.status}`);
    }

    const data = await response.json();

    return data;
} 

function parsePhotonResult(data)
{
    if(!data.features || data.features.length === 0)
    {
        return "Ismeretlen cím";
    }

    const props = data.features[0].properties;

    const street = props.name || "";
    const district = props.district || "";
    const city = props.city || props.town || props.village || "";

    console.log(street);
    console.log(district);
    console.log(city);

    address.textContent = city + /*" " + district + */" " + street;
}

const es = new EventSource("/events");

es.addEventListener("mqtt", async (e)=> {
    const {topic, message} = JSON.parse(e.data);
    
    const {device_id, latitude, longitude, altitude, stepcounter, fall_detected, battery_volts, time_utc} = message;

    lat = latitude;
    long = longitude;

    console.log("device_id:", device_id);
    console.log("latitude:", latitude);
    console.log("longitude:", longitude);
    console.log("altitude:", altitude);
    console.log("stepcounter:", stepcounter);
    console.log("fall_detected:", fall_detected);
    console.log("battery_volts:", battery_volts);
    console.log("time_utc:", time_utc);

    let data = await reverseGeocodePhoton(lat, long);
    parsePhotonResult(data);
});




