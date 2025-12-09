const express = require("express");
const mqtt = require("mqtt");
const path = require("path");

const app = express();

app.use(express.static(path.join(__dirname, "public")));
app.use(express.json());

app.use((req, res, next) => {
    res.setHeader(
        "Content-Security-Policy",
        [
            "default-src 'self'",
            "connect-src 'self'",
            "img-src 'self' data:",
            "script-src 'self'",
            "style-src 'self' 'unsafe-inline'",
        ].join("; ")
    );
    next();
});

var options = 
{
    host:"e2f51f5d457d46a88721445a6d521eaf.s1.eu.hivemq.cloud",
    port: 8883,
    protocol: "mqtts",
    username: "USER-NAME",
    password: "USER-PASSWORD",
}

var client = mqtt.connect(options);

client.on("connect", function(){
    console.log("connected");
});

client.on("error", function(error){
    console.log(error);
});

/**@type {SET<import('http').ServerResponse>} */
const sseClients = new Set();

function broadcastMQTT(data)
{
    const payload = `event: mqtt\ndata: ${JSON.stringify(data)}\n\n`;
    for(const res of sseClients)
    {
        res.write(payload);
    }
}

client.on("message", function(topic, message){
    const raw = message.toString();
    let msg;

    try
    {
        msg = JSON.parse(raw);
    }
    catch(e)
    {
        console.warn("Hibás JSON a brokertől:", e, raw);
        return;
    }

    if(!msg || typeof msg !== "object")
    {
        return;
    }

    if(!msg.device_id || msg.latitude === undefined || msg.longitude === undefined)
    {
        console.warn("Hiányos üzenet:", msg);
        return;
    }

    const enriched = {
        ...msg,
        battery_volts: msg.battery_voltage != null ? msg.battery_voltage / 1000 : null,
        received_at: new Date().toISOString(),
        topic,
    };

    broadcastMQTT({topic, message: enriched});

});

client.subscribe("nrf-3869/data");
client.subscribe("nrf-3869/latestData");

app.get("/events", (req, res) =>{
    res.writeHead(200, {
        "Content-Type": "text/event-stream",
        "Cache-Control": "no-cache",
        Connection: "keep-alive",
    });

    res.write(": connected\n\n");

    //Felvétel kliens körbe
    sseClients.add(res);

    //Keep-alive kommentek 15mp-énként
    const ka = setInterval(() =>{
        res.write(`: keepalive ${Date.now()}\n\n`);
    }, 15000);

    //Bezáráskor törlés
    req.on("close", ()=>{
        clearInterval(ka);
        sseClients.delete(res);
    });
});

app.post("/publish", (req, res) =>{
    const {topic, payload, qos = 0, retain = false} = req.body || {};

    if(!topic || typeof payload == "undefined")
    {
        return res.status(400).json({error: "topic és payload kötelező"});
    }

    /*if(!topic.startsWith("device/"))
    {
        return res.status(403).json({error: "Tiltott topic"});
    }*/

    client.publish(topic, String(payload), {qos, retain}, (err) => {
        if(err)
        {
            return res.status(500).json({error: "Publish hiba", details: String(err)});
        }
        res.json({ok: true});
    });
});

app.listen(3000, () => console.log("HTTP on: 3000"));